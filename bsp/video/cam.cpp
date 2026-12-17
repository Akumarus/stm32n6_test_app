#include "cam.hpp"

Cam::Cam(Video<Pipe2<&hdcmipp>> &video) : video_(video), sccb(i2c), sensor(sccb)
{
    video_.config().inp = IspTypes::Inp::Rggb;
    video_.config().bits = 10;
    video_.config().wb = IspTypes::WBGain(1930, 1000, 1780);
}

bool Cam::init(const OutputResolution &res, VideoFormat format, uint32_t bufferAddr)
{
    RETURN_IF_FALSE(i2c.init());
    RETURN_IF_FALSE(csi.init());
    RETURN_IF_FALSE(sensor.Init());
    RETURN_IF_FALSE(sensor.SetExposure(30000));

    RETURN_IF_FALSE(video_.init(res, format, bufferAddr));
    return configAddress(format);
}

bool Cam::configure(const OutputResolution &res, VideoFormat format)
{
    RETURN_IF_FALSE(video_.init(res, format, video_.rawImageAddr()));
    return configAddress(format);
}

bool Cam::configAddress(VideoFormat format)
{
    const uint32_t addr = video_.rawImageAddr();
    RETURN_IF_ZERO(addr);
    RETURN_IF_ZERO(video_.width());
    RETURN_IF_ZERO(video_.height());

    if (format == VideoFormat::Rgb565)
        return csi.configAddress(addr);

    const uint32_t vAddr = addr + video_.rawImageYLen();
    const uint32_t uAddr = vAddr + video_.rawImageCLen();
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
