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

bool Csi::StartCaptureRgb(uint32_t addr)
{
    frameReady = false;
    return HAL_DCMIPP_CSI_PIPE_Start(&hdcmipp, DCMIPP_PIPE1, DCMIPP_VIRTUAL_CHANNEL0, addr,
                                     DCMIPP_MODE_SNAPSHOT) == HAL_OK;
}

bool Csi::StartCaptureContinuous(const DCMIPP_FullPlanarDstAddressTypeDef &a)
{
    frameReady = false;
    auto addr = a;
    return HAL_DCMIPP_CSI_PIPE_FullPlanarStart(&hdcmipp, DCMIPP_PIPE1, DCMIPP_VIRTUAL_CHANNEL0,
                                               &addr, DCMIPP_MODE_CONTINUOUS) == HAL_OK;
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