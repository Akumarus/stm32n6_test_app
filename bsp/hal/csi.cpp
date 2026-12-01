#include "csi.hpp"
#include "dcmipp.h"
#include "stm32n6xx_hal_dcmipp.h"

bool Csi::Init()
{
    MX_DCMIPP_Init();
    __HAL_DCMIPP_CSI_ENABLE_IT(CSI, DCMIPP_CSI_IT_SOF0 | DCMIPP_CSI_IT_EOF0);
    return true;
}

bool Csi::StartCapture(uint32_t addr)
{
    frameReady = false;
    auto res = HAL_DCMIPP_CSI_PIPE_Start(&hdcmipp, DCMIPP_PIPE1, DCMIPP_VIRTUAL_CHANNEL0, addr,
                                         DCMIPP_MODE_SNAPSHOT);
    return (res == HAL_OK) ? true : false;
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