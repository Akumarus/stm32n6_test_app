#include "csi.hpp"

extern "C" {

void HAL_DCMIPP_PIPE_FrameEventCallback(DCMIPP_HandleTypeDef *hdcmipp, uint32_t Pipe)
{
    (void)hdcmipp;
    if (Pipe == DCMIPP_PIPE0) {
        Csi1::OnPipe0Frame();
    } else if (Pipe == DCMIPP_PIPE1) {
        Csi1::OnFrame();
    } else if (Pipe == DCMIPP_PIPE2) {
        Csi1::OnPipe2Frame();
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
        Csi1::OnPipe1Frame();
}
void HAL_DCMIPP_CSI_EndOfFrameEventCallback(DCMIPP_HandleTypeDef *h, uint32_t vc)
{
    (void)h;
    (void)vc;
}
void HAL_DCMIPP_CSI_LineErrorCallback(DCMIPP_HandleTypeDef *h, uint32_t lane) {}
}
