#include "cam.hpp"

Cam::Cam(Video<Pipe1<&hdcmipp>> &video) : video_(video), sccb(i2c), sensor(sccb)
{
    video_.config().inp = IspTypes::Inp::Rggb;
    video_.config().bits = 10;
    video_.config().wb = IspTypes::WBGain(1930, 1000, 1780);
}

bool Cam::init(const OutputResolution &res, VideoFormat format, uint32_t bufferAddr)
{
    RETURN_IF_FALSE(i2c.init());
    RETURN_IF_FALSE(video_.csi().init());
    RETURN_IF_FALSE(sensor.Init());
    RETURN_IF_FALSE(sensor.SetExposure(30000));

    RETURN_IF_FALSE(video_.init(res, format, bufferAddr));
    return true;
}

bool Cam::configure(const OutputResolution &res, VideoFormat format)
{
    RETURN_IF_FALSE(video_.init(res, format, video_.rawImageAddr()));
    return true;
}

bool Cam::startCapture()
{
    RETURN_IF_FALSE(sensor.SetStream(true));
    RETURN_IF_FALSE(video_.csi().enableCapture());
    return true;
}

bool Cam::startStream()
{
    RETURN_IF_FALSE(sensor.SetStream(true));
    RETURN_IF_FALSE(video_.csi().enableStream());
    return true;
}

bool Cam::stop()
{
    RETURN_IF_FALSE(video_.csi().disableStream());
    RETURN_IF_FALSE(sensor.SetStream(false));
    return true;
}
