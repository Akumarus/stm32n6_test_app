#include "cam.hpp"
#include "../macro.hpp"

bool Cam::init()
{
    RETURN_IF_FALSE(i2c.init());
    RETURN_IF_FALSE(csi.init());
    return sensor.Init();
}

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
    RETURN_IF_FALSE(sensor.SetStream(true));
    RETURN_IF_FALSE(csi.enableCapture());
    return true;
}

bool Cam::startStream()
{
    RETURN_IF_FALSE(sensor.SetStream(true));
    RETURN_IF_FALSE(csi.enableStream());
    return true;
}

bool Cam::stop()
{
    RETURN_IF_FALSE(csi.disableStream());
    RETURN_IF_FALSE(sensor.SetStream(false));
    return true;
}
