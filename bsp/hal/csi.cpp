#include "csi.hpp"
#include <cmath>

bool Csi::Init()
{
    MX_DCMIPP_Init();
    __HAL_DCMIPP_CSI_ENABLE_IT(CSI, DCMIPP_CSI_IT_SOF0 | DCMIPP_CSI_IT_EOF0);
    return true;
}

bool Csi::StartCapture(const DCMIPP_FullPlanarDstAddressTypeDef &a)
{
    frameReady = false;
    auto addr = a;
    return HAL_DCMIPP_CSI_PIPE_FullPlanarStart(&hdcmipp, DCMIPP_PIPE1, DCMIPP_VIRTUAL_CHANNEL0,
                                               &addr, DCMIPP_MODE_SNAPSHOT) == HAL_OK;
}

bool Csi::StartStream(uint32_t addr)
{
    auto res = HAL_DCMIPP_CSI_PIPE_Start(&hdcmipp, DCMIPP_PIPE1, DCMIPP_VIRTUAL_CHANNEL0, addr,
                                         DCMIPP_MODE_CONTINUOUS);
    return (res == HAL_OK) ? true : false;
}

bool Csi::StopStream()
{
    auto res = HAL_DCMIPP_CSI_PIPE_Stop(&hdcmipp, DCMIPP_PIPE1, DCMIPP_VIRTUAL_CHANNEL0);
    return (res == HAL_OK) ? true : false;
}

bool Csi::StartPreview(uint32_t addr, uint32_t outW, uint32_t outH,
                       uint32_t inW, uint32_t inH)
{
    static bool shareEnabled = false;

    if (!shareEnabled) {
        if (HAL_DCMIPP_PIPE_CSI_EnableShare(&hdcmipp, DCMIPP_PIPE2) != HAL_OK)
            return false;
        shareEnabled = true;
    }

    /* Кроп по вертикали под соотношение сторон 800x480. */
    uint32_t cropH = uint32_t((uint64_t(inW) * outH + outW / 2u) / outW);
    cropH = (cropH + 1u) & ~1u;
    if (cropH > inH)
        cropH = inH;
    uint32_t cropStart = ((inH - cropH) / 2u) & ~1u;

    if (cropH == inH) {
        (void)HAL_DCMIPP_PIPE_DisableCrop(&hdcmipp, DCMIPP_PIPE2);
    } else {
        DCMIPP_CropConfTypeDef c = {};
        c.HStart = 0;
        c.VStart = cropStart;
        c.HSize = inW;
        c.VSize = cropH;
        c.PipeArea = DCMIPP_POSITIVE_AREA;
        if (HAL_DCMIPP_PIPE_SetCropConfig(&hdcmipp, DCMIPP_PIPE2, &c) != HAL_OK)
            return false;
        if (HAL_DCMIPP_PIPE_EnableCrop(&hdcmipp, DCMIPP_PIPE2) != HAL_OK)
            return false;
    }

    DCMIPP_PipeConfTypeDef p = {};
    p.FrameRate = DCMIPP_FRAME_RATE_ALL;
    p.PixelPackerFormat = DCMIPP_PIXEL_PACKER_FORMAT_RGB565_1;
    p.PixelPipePitch = outW * 2u;
    if (HAL_DCMIPP_PIPE_SetConfig(&hdcmipp, DCMIPP_PIPE2, &p) != HAL_OK)
        return false;

    DCMIPP_DownsizeTypeDef d = {};
    d.HRatio = uint32_t((float(inW) / float(outW)) * 8192.F);
    d.VRatio = uint32_t((float(cropH) / float(outH)) * 8192.F);
    d.HSize = outW;
    d.VSize = outH;
    d.HDivFactor = uint32_t(std::floor((1024.F * 8192.F - 1.F) / float(d.HRatio)));
    d.VDivFactor = uint32_t(std::floor((1024.F * 8192.F - 1.F) / float(d.VRatio)));
    if (HAL_DCMIPP_PIPE_SetDownsizeConfig(&hdcmipp, DCMIPP_PIPE2, &d) != HAL_OK)
        return false;
    if (HAL_DCMIPP_PIPE_EnableDownsize(&hdcmipp, DCMIPP_PIPE2) != HAL_OK)
        return false;

    if (HAL_DCMIPP_PIPE_SetMemoryAddress(&hdcmipp, DCMIPP_PIPE2, DCMIPP_MEMORY_ADDRESS_0, addr) !=
        HAL_OK)
        return false;

    return HAL_DCMIPP_CSI_PIPE_Start(&hdcmipp, DCMIPP_PIPE2, DCMIPP_VIRTUAL_CHANNEL1, addr,
                                     DCMIPP_MODE_CONTINUOUS) == HAL_OK;
}

bool Csi::StopPreview()
{
    return HAL_DCMIPP_CSI_PIPE_Stop(&hdcmipp, DCMIPP_PIPE2, DCMIPP_VIRTUAL_CHANNEL1) == HAL_OK;
}

bool Csi::SetVideoMode(uint32_t outW, uint32_t outH,
                       uint32_t inW, uint32_t inH,
                       uint32_t cropVStart, uint32_t cropVSize)
{
    if (outW == 0 || outH == 0 || inW == 0 || inH == 0)
        return false;

    bool ok = true;

    if (cropVSize == 0 || cropVSize == inH) {
        cropVSize = inH;
        HAL_DCMIPP_PIPE_DisableCrop(&hdcmipp, DCMIPP_PIPE1);
    } else {
        DCMIPP_CropConfTypeDef c = {};
        c.HStart = 0;
        c.VStart = cropVStart;
        c.HSize = inW;
        c.VSize = cropVSize;
        c.PipeArea = DCMIPP_POSITIVE_AREA;
        ok = (HAL_DCMIPP_PIPE_SetCropConfig(&hdcmipp, DCMIPP_PIPE1, &c) == HAL_OK);
        ok = (HAL_DCMIPP_PIPE_EnableCrop(&hdcmipp, DCMIPP_PIPE1) == HAL_OK) && ok;
    }

    DCMIPP_PipeConfTypeDef pc = {};
    pc.FrameRate = DCMIPP_FRAME_RATE_ALL;
    pc.PixelPipePitch = outW;
    pc.PixelPackerFormat = DCMIPP_PIXEL_PACKER_FORMAT_YUV420_3;
    ok = (HAL_DCMIPP_PIPE_SetConfig(&hdcmipp, DCMIPP_PIPE1, &pc) == HAL_OK) && ok;

    DCMIPP_DownsizeTypeDef d = {};
    d.HRatio = (uint32_t)(((float)inW / (float)outW) * 8192.F);
    d.VRatio = (uint32_t)(((float)cropVSize / (float)outH) * 8192.F);
    d.HSize = outW;
    d.VSize = outH;
    d.HDivFactor = (uint32_t)std::floor((1024.F * 8192.F - 1.F) / (float)d.HRatio);
    d.VDivFactor = (uint32_t)std::floor((1024.F * 8192.F - 1.F) / (float)d.VRatio);

    ok = (HAL_DCMIPP_PIPE_SetDownsizeConfig(&hdcmipp, DCMIPP_PIPE1, &d) == HAL_OK) && ok;
    ok = (HAL_DCMIPP_PIPE_EnableDownsize(&hdcmipp, DCMIPP_PIPE1) == HAL_OK) && ok;
    return ok;
}

bool Csi::SetBitDepth(uint8_t bits)
{
    DCMIPP_CSI_PIPE_ConfTypeDef cfg = {};
    cfg.DataTypeMode = DCMIPP_DTMODE_DTIDA;
    cfg.DataTypeIDA = (bits == 12) ? DCMIPP_DT_RAW12 : DCMIPP_DT_RAW10;
    cfg.DataTypeIDB = cfg.DataTypeIDA;

    if (HAL_DCMIPP_CSI_PIPE_SetConfig(&hdcmipp, DCMIPP_PIPE1, &cfg) != HAL_OK)
        return false;

    uint32_t fmt = (bits == 12) ? DCMIPP_CSI_DT_BPP12 : DCMIPP_CSI_DT_BPP10;
    return HAL_DCMIPP_CSI_SetVCConfig(&hdcmipp, 0, fmt) == HAL_OK;
}

namespace {
/* Усиление в тысячных долях -> Shift/Multiplier DCMIPP (128 = x1.0). */
void GainToShiftMult(uint32_t milli, uint8_t &shift, uint8_t &mult)
{
    if (milli < 100)
        milli = 100;
    if (milli > 8000)
        milli = 8000;

    uint32_t v = (milli * 128u + 500u) / 1000u;
    shift = 0;
    while (v > 255u) {
        v = (v + 1u) / 2u;
        shift++;
    }
    mult = uint8_t(v);
}
} // namespace

bool Csi::SetWhiteBalance(uint32_t rMilli, uint32_t gMilli, uint32_t bMilli)
{
    DCMIPP_ExposureConfTypeDef cfg = {};
    GainToShiftMult(rMilli, cfg.ShiftRed, cfg.MultiplierRed);
    GainToShiftMult(gMilli, cfg.ShiftGreen, cfg.MultiplierGreen);
    GainToShiftMult(bMilli, cfg.ShiftBlue, cfg.MultiplierBlue);

    if (HAL_DCMIPP_PIPE_SetISPExposureConfig(&hdcmipp, DCMIPP_PIPE1, &cfg) != HAL_OK)
        return false;
    return HAL_DCMIPP_PIPE_EnableISPExposure(&hdcmipp, DCMIPP_PIPE1) == HAL_OK;
}

extern "C" {

void HAL_DCMIPP_PIPE_FrameEventCallback(DCMIPP_HandleTypeDef *hdcmipp, uint32_t Pipe)
{
    (void)hdcmipp;
    if (Pipe == DCMIPP_PIPE1) {
        Csi::OnFrame();
    } else if (Pipe == DCMIPP_PIPE2) {
        Csi::OnPreviewFrame();
    }
}

void HAL_DCMIPP_PIPE_VsyncEventCallback(DCMIPP_HandleTypeDef *h, uint32_t pipe)
{
    (void)h;
    (void)pipe;
}
void HAL_DCMIPP_PIPE_ErrorCallback(DCMIPP_HandleTypeDef *h, uint32_t pipe)
{
    (void)h;
    (void)pipe;
}
void HAL_DCMIPP_ErrorCallback(DCMIPP_HandleTypeDef *h) { (void)h; }
void HAL_DCMIPP_CSI_StartOfFrameEventCallback(DCMIPP_HandleTypeDef *h, uint32_t vc)
{
    (void)h;
    if (vc == DCMIPP_VIRTUAL_CHANNEL0)
        Csi::OnSensorFrame();
}
void HAL_DCMIPP_CSI_EndOfFrameEventCallback(DCMIPP_HandleTypeDef *h, uint32_t vc)
{
    (void)h;
    (void)vc;
}
void HAL_DCMIPP_CSI_LineErrorCallback(DCMIPP_HandleTypeDef *h, uint32_t lane) {}
}