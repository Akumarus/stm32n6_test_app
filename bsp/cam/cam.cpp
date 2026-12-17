#include "cam.hpp"
#include "../macro.hpp"

/* DCMIPP YUV420_3 = YV12: в памяти сначала Y, затем V, затем U.
   HAL называет эти адреса UAddress/VAddress, поэтому порядок сохраняем
   как в рабочем YUV-варианте, а при кодировании меняем Cb/Cr местами. */
bool Cam::config(uint32_t addr, uint32_t width, uint32_t height, VideoFormat format)
{
    RETURN_IF_ZERO(addr);
    RETURN_IF_ZERO(width);
    RETURN_IF_ZERO(height);

    if (format == VideoFormat::Rgb565)
        return csi.configAddress(addr);

    const uint32_t yLen = width * height;
    const uint32_t cLen = yLen / 4;
    const uint32_t vAddr = addr + yLen;
    const uint32_t uAddr = vAddr + cLen;
    const DCMIPP_FullPlanarDstAddressTypeDef planes = {addr, vAddr, uAddr};
    return csi.configAddress(&planes);
}

bool Cam::startCapture()
{
    return csi.enableCapture();
}

bool Cam::startStream()
{
    return csi.enableStream();
}

bool Cam::stop()
{
    return csi.disableStream();
}
