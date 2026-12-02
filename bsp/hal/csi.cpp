#include "csi.hpp"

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
    if (Pipe == DCMIPP_PIPE1) {
        Csi::OnFrame();
    }
}

void HAL_DCMIPP_PIPE_VsyncEventCallback(DCMIPP_HandleTypeDef *h, uint32_t pipe) {}
void HAL_DCMIPP_PIPE_ErrorCallback(DCMIPP_HandleTypeDef *h, uint32_t pipe) {}
void HAL_DCMIPP_ErrorCallback(DCMIPP_HandleTypeDef *h) {}
void HAL_DCMIPP_CSI_StartOfFrameEventCallback(DCMIPP_HandleTypeDef *h, uint32_t vc) {}
void HAL_DCMIPP_CSI_EndOfFrameEventCallback(DCMIPP_HandleTypeDef *h, uint32_t vc) {}
void HAL_DCMIPP_CSI_LineErrorCallback(DCMIPP_HandleTypeDef *h, uint32_t lane) {}
}