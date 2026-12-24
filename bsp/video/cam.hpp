#pragma once
#include "../hal/core/isp_base.hpp"
#include "../hal/stm32/csi.hpp"
#include "../hal/stm32/i2c.hpp"
#include "../hal/stm32/isp/pipe1.hpp"
#include "../macro.hpp"
#include "../sccb/sccb.hpp"
#include "sensor.hpp"
#include "video.hpp"
#include <cstdint>

class Cam {
  public:
    explicit Cam(Video<Pipe1<&hdcmipp>> &video);

    /* Инициализирует I2C/CSI и определяет сенсор (IMX335/IMX662). */
    bool probe();
    bool init(const OutputResolution &res, VideoFormat format, uint32_t bufferAddr = 0x90000000u);
    bool configure(const OutputResolution &res, VideoFormat format);
    bool configureHdr(const OutputResolution &res, VideoFormat format, uint32_t buffer0,
                      uint32_t buffer1);

    OutputResolution resolveOutput(uint8_t outputMode, uint8_t sensorMode) const;
    OutputResolution resolveOutputSize(uint32_t width, uint32_t height, uint8_t sensorMode) const;
    const char *sensorName() const { return sensor_ != nullptr ? sensor_->Name() : "NO CAMERA"; }
    bool hdrSupported() const { return sensor_ != nullptr && sensor_->HdrSupported(); }

    IspTypes::Config &config() { return video_.config(); }
    Pipe1<&hdcmipp> &isp() { return video_.isp(); }

    uint32_t width() const { return video_.width(); }
    uint32_t height() const { return video_.height(); }
    uint8_t *frameBuffer() const { return video_.frameBuffer(); }
    uint32_t rawImageYLen() const { return video_.rawImageYLen(); }
    uint32_t rawImageCLen() const { return video_.rawImageCLen(); }

    bool setMode(uint8_t mode, uint8_t bits = 10);
    bool setHdr(bool on);
    bool setHdrExposure(uint32_t longUs, uint32_t shortUs);
    bool setExposure(uint32_t us);
    bool setGain(uint32_t mDb);
    bool setExposureGain(uint32_t us, uint32_t mDb);
    uint32_t gainMdb() const;

    bool startCapture();
    bool startHdrCapture();
    bool startStream();
    bool stop();

  private:
    Video<Pipe1<&hdcmipp>> &video_;

    I2c<&hi2c1> i2c{100};
    Sccb<I2c<&hi2c1>> sccb;
    Sensor *sensor_ = nullptr;
    bool probed_ = false;
};
