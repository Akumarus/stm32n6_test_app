#include "csi.hpp"
#include "../macro.hpp"

bool Csi::Init()
{
    MX_DCMIPP_Init();
    __HAL_DCMIPP_CSI_ENABLE_IT(CSI, DCMIPP_CSI_IT_SOF0 | DCMIPP_CSI_IT_EOF0);
    return true;
}

bool Csi::configBitDepth(uint8_t bits)
{
    DCMIPP_CSI_PIPE_ConfTypeDef cfg = {};
    cfg.DataTypeMode = DCMIPP_DTMODE_DTIDA;
    cfg.DataTypeIDA = (bits == 12) ? DCMIPP_DT_RAW12 : DCMIPP_DT_RAW10;
    cfg.DataTypeIDB = cfg.DataTypeIDA;

    RETURN_IF_FALSE(HAL_DCMIPP_CSI_PIPE_SetConfig(&hdcmipp, DCMIPP_PIPE1, &cfg) == HAL_OK);

    const uint32_t fmt = (bits == 12) ? DCMIPP_CSI_DT_BPP12 : DCMIPP_CSI_DT_BPP10;
    return HAL_DCMIPP_CSI_SetVCConfig(&hdcmipp, 0, fmt) == HAL_OK;
}

bool Csi::configAddress(uint32_t addr)
{
    singleAddr = addr;
    bufferFormat = BufferFormat::Single;
    return true;
}

bool Csi::configAddress(const DCMIPP_SemiPlanarDstAddressTypeDef *addr)
{
    if (addr == nullptr)
        return false;

    semiAddr = *addr;
    bufferFormat = BufferFormat::SemiPlanar;
    return true;
}

bool Csi::configAddress(const DCMIPP_FullPlanarDstAddressTypeDef *addr)
{
    if (addr == nullptr)
        return false;

    fullAddr = *addr;
    bufferFormat = BufferFormat::FullPlanar;
    return true;
}

template <uint32_t Mode>
bool Csi::start()
{
    switch (bufferFormat) {
        case BufferFormat::Single:
            return HAL_DCMIPP_CSI_PIPE_Start(&hdcmipp, DCMIPP_PIPE1, DCMIPP_VIRTUAL_CHANNEL0,
                                             singleAddr, Mode) == HAL_OK;

        case BufferFormat::SemiPlanar:
            return HAL_DCMIPP_CSI_PIPE_SemiPlanarStart(
                       &hdcmipp, DCMIPP_PIPE1, DCMIPP_VIRTUAL_CHANNEL0, &semiAddr, Mode) == HAL_OK;

        case BufferFormat::FullPlanar:
            return HAL_DCMIPP_CSI_PIPE_FullPlanarStart(
                       &hdcmipp, DCMIPP_PIPE1, DCMIPP_VIRTUAL_CHANNEL0, &fullAddr, Mode) == HAL_OK;

        default: return false;
    }
}

bool Csi::enableStreamImpl()
{
    frameReady = false;
    return start<DCMIPP_MODE_CONTINUOUS>();
}

bool Csi::disableStreamImpl()
{
    return HAL_DCMIPP_CSI_PIPE_Stop(&hdcmipp, DCMIPP_PIPE1, DCMIPP_VIRTUAL_CHANNEL0) == HAL_OK;
}

bool Csi::enableCaptureImpl()
{
    frameReady = false;
    return start<DCMIPP_MODE_SNAPSHOT>();
}

bool Csi::disableCaptureImpl() { return disableStreamImpl(); }

extern "C" {

void HAL_DCMIPP_PIPE_FrameEventCallback(DCMIPP_HandleTypeDef *hdcmipp, uint32_t Pipe)
{
    (void)hdcmipp;
    if (Pipe == DCMIPP_PIPE0) {
        Csi::OnPipe0Frame();
    } else if (Pipe == DCMIPP_PIPE1) {
        Csi::OnFrame();
    } else if (Pipe == DCMIPP_PIPE2) {
        Csi::OnPipe2Frame();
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
        Csi::OnPipe1Frame();
}
void HAL_DCMIPP_CSI_EndOfFrameEventCallback(DCMIPP_HandleTypeDef *h, uint32_t vc)
{
    (void)h;
    (void)vc;
}
void HAL_DCMIPP_CSI_LineErrorCallback(DCMIPP_HandleTypeDef *h, uint32_t lane) {}
}
