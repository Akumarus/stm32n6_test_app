#include "cam.hpp"
#include "../hal/stm32/stm32n657.hpp"

Cam::Cam(Video<Pipe1<&hdcmipp>> &video) : video_(video), sccb(i2c)
{
    video_.config().inp = IspTypes::Inp::Rggb;
    video_.config().bits = 10;
    video_.config().wb = IspTypes::WBGain(1930, 1000, 1780);
}

bool Cam::probe()
{
    if (probed_)
        return true;

    GpioC08::Init(GpioMode::OutputPushPull, GpioPull::None, GpioSpeed::Low);
    GpioC08::Write(GpioLvl::High);
    HAL_Delay(200);

    RETURN_IF_FALSE(i2c.init());
    RETURN_IF_FALSE(video_.initCsi());

    sensor_ = Sensor::Detect(sccb);
    RETURN_IF_NULL(sensor_);
    video_.config().inp = sensor_->BayerPattern();
    video_.setPhyBitrate(sensor_->LinkBitrateMbps());
    probed_ = true;
    return true;
}

OutputResolution Cam::resolveOutput(uint8_t outputMode, uint8_t sensorMode) const
{
    return sensor_ != nullptr
               ? ResolveIspOutput(outputMode, sensor_->ModeGeometry(sensorMode))
               : OutputResolution{};
}

OutputResolution Cam::resolveOutputSize(uint32_t width, uint32_t height, uint8_t sensorMode) const
{
    return sensor_ != nullptr
               ? ResolveIspOutputForSize(width, height, sensor_->ModeGeometry(sensorMode))
               : OutputResolution{};
}

bool Cam::init(const OutputResolution &res, VideoFormat format, uint32_t bufferAddr)
{
    RETURN_IF_FALSE(probe());
    RETURN_IF_FALSE(sensor_->Init());
    RETURN_IF_FALSE(setExposure(30000));

    RETURN_IF_FALSE(video_.init(res, format, bufferAddr));
    return true;
}

bool Cam::configure(const OutputResolution &res, VideoFormat format)
{
    RETURN_IF_FALSE(video_.init(res, format, video_.rawImageAddr()));
    return true;
}

bool Cam::configureHdr(const OutputResolution &res, VideoFormat format, uint32_t buffer0,
                       uint32_t buffer1)
{
    RETURN_IF_FALSE(video_.initHdr(res, format, buffer0, buffer1));
    return true;
}

bool Cam::setMode(uint8_t mode, uint8_t bits)
{
    RETURN_IF_NULL(sensor_);
    video_.config().bits = bits;
    RETURN_IF_FALSE(sensor_->SetMode(mode, bits));
    video_.setPhyBitrate(sensor_->LinkBitrateMbps());
    return true;
}

bool Cam::setHdr(bool on)
{
    RETURN_IF_NULL(sensor_);
    RETURN_IF_FALSE(sensor_->SetHdr(on));
    return true;
}

bool Cam::setHdrExposure(uint32_t longUs, uint32_t shortUs)
{
    RETURN_IF_NULL(sensor_);
    RETURN_IF_FALSE(sensor_->SetHdrExposure(longUs, shortUs));
    return true;
}

bool Cam::setExposure(uint32_t us)
{
    RETURN_IF_NULL(sensor_);
    return sensor_->SetExposure(us);
}

bool Cam::setGain(uint32_t mDb)
{
    RETURN_IF_NULL(sensor_);
    return sensor_->SetGain(mDb);
}

bool Cam::setExposureGain(uint32_t us, uint32_t mDb)
{
    RETURN_IF_NULL(sensor_);
    return sensor_->SetExposureGain(us, mDb);
}

uint32_t Cam::gainMdb() const
{
    return sensor_ != nullptr ? sensor_->GainMdb() : 0;
}

bool Cam::startCapture()
{
    RETURN_IF_NULL(sensor_);
    RETURN_IF_FALSE(sensor_->SetStream(true));
    RETURN_IF_FALSE(video_.startCapture());
    return true;
}

bool Cam::startHdrCapture()
{
    RETURN_IF_NULL(sensor_);
    RETURN_IF_FALSE(sensor_->SetStream(true));
    RETURN_IF_FALSE(video_.startHdrCapture());
    return true;
}

bool Cam::startStream()
{
    RETURN_IF_NULL(sensor_);
    RETURN_IF_FALSE(sensor_->SetStream(true));
    RETURN_IF_FALSE(video_.startStream());
    return true;
}

bool Cam::stop()
{
    RETURN_IF_NULL(sensor_);
    RETURN_IF_FALSE(video_.stop());
    RETURN_IF_FALSE(sensor_->SetStream(false));
    return true;
}
