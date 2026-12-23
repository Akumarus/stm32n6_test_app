#include "cam.hpp"
#include "../hal/stm32/stm32n657.hpp"

Cam::Cam(Video<Pipe1<&hdcmipp>> &video)
    : video_(video), sccb(i2c), imx335_(sccb), imx662_(sccb)
{
    video_.config().inp = IspTypes::Inp::Rggb;
    video_.config().bits = 10;
    video_.config().wb = IspTypes::WBGain(1930, 1000, 1780);
}

bool Cam::probe()
{
    if (probed_)
        return true;

    /* PC8 (NRST_CAM на CN14.17) через обратный шлейф идёт на J1.6 PON
       модуля камеры. Включаем PON и ждём стабилизации питания сенсора. */
    GpioC08::Init(GpioMode::OutputPushPull, GpioPull::None, GpioSpeed::Low);
    GpioC08::Write(GpioLvl::High);
    HAL_Delay(200);

    RETURN_IF_FALSE(i2c.init());
    RETURN_IF_FALSE(video_.initCsi());

    sensor_ = SensorType::Imx335;
    uint16_t addr = 0x34;
#if defined(CAMERA_SENSOR_FORCE_IMX662)
    sensor_ = SensorType::Imx662;
    Imx662::FindAddress(sccb, addr);
    imx662_.SetAddress(addr);
#elif !defined(CAMERA_SENSOR_FORCE_IMX335)
    if (Imx662::Probe(sccb, addr)) {
        sensor_ = SensorType::Imx662;
        imx662_.SetAddress(addr);
    }
#endif

    /* IMX662: выходной Bayer-порядок RGGB (см. Image Data output format
       в datasheet, Pixel Array Image Drawing), 2 lane 720 Mbps -> D-PHY 700. */
    video_.config().inp = IspTypes::Inp::Rggb;
    if (sensor_ == SensorType::Imx662)
        video_.setPhyBitrate(DCMIPP_CSI_PHY_BT_700);

    probed_ = true;
    return true;
}

bool Cam::init(const OutputResolution &res, VideoFormat format, uint32_t bufferAddr)
{
    RETURN_IF_FALSE(probe());

    if (sensor_ == SensorType::Imx662)
        RETURN_IF_FALSE(imx662_.Init());
    else
        RETURN_IF_FALSE(imx335_.Init());
    RETURN_IF_FALSE(setExposure(30000));

    RETURN_IF_FALSE(video_.init(res, format, bufferAddr));
    return true;
}

bool Cam::configure(const OutputResolution &res, VideoFormat format)
{
    RETURN_IF_FALSE(video_.init(res, format, video_.rawImageAddr()));
    return true;
}

bool Cam::setMode(uint8_t mode, uint8_t bits)
{
    video_.config().bits = bits;
    if (sensor_ == SensorType::Imx662)
        return imx662_.SetMode(mode, bits);
    return imx335_.SetMode(mode, bits);
}

bool Cam::setExposure(uint32_t us)
{
    if (sensor_ == SensorType::Imx662)
        return imx662_.SetExposure(us);
    return imx335_.SetExposure(us);
}

bool Cam::setGain(uint32_t mDb)
{
    if (sensor_ == SensorType::Imx662)
        return imx662_.SetGain(mDb);
    return imx335_.SetGain(mDb);
}

bool Cam::setExposureGain(uint32_t us, uint32_t mDb)
{
    if (sensor_ == SensorType::Imx662)
        return imx662_.SetExposureGain(us, mDb);
    return imx335_.SetExposureGain(us, mDb);
}

uint32_t Cam::gainMdb() const
{
    return sensor_ == SensorType::Imx662 ? imx662_.GainMdb() : imx335_.GainMdb();
}

bool Cam::startCapture()
{
    RETURN_IF_FALSE(sensor_ == SensorType::Imx662 ? imx662_.SetStream(true)
                                                  : imx335_.SetStream(true));
    RETURN_IF_FALSE(video_.startCapture());
    return true;
}

bool Cam::startStream()
{
    RETURN_IF_FALSE(sensor_ == SensorType::Imx662 ? imx662_.SetStream(true)
                                                  : imx335_.SetStream(true));
    RETURN_IF_FALSE(video_.startStream());
    return true;
}

bool Cam::stop()
{
    RETURN_IF_FALSE(video_.stop());
    RETURN_IF_FALSE(sensor_ == SensorType::Imx662 ? imx662_.SetStream(false)
                                                  : imx335_.SetStream(false));
    return true;
}
