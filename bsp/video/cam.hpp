#pragma once
#include "../hal/core/isp_base.hpp"
#include "../hal/stm32/csi.hpp"
#include "../hal/stm32/i2c.hpp"
#include "../hal/stm32/isp/pipe2.hpp"
#include "../macro.hpp"
#include "../imx335/imx335.hpp"
#include "../sccb/sccb.hpp"
#include "video.hpp"
#include <cstdint>

class Cam {
  public:
    explicit Cam(Video<Pipe2<&hdcmipp>> &video);

    bool init(const OutputResolution &res, VideoFormat format, uint32_t bufferAddr = 0x90000000u);
    bool configure(const OutputResolution &res, VideoFormat format);

    IspTypes::Config &config() { return video_.config(); }
    Pipe2<&hdcmipp> &isp() { return video_.isp(); }

    uint32_t width() const { return video_.width(); }
    uint32_t height() const { return video_.height(); }
    uint8_t *frameBuffer() const { return video_.frameBuffer(); }
    uint32_t rawImageYLen() const { return video_.rawImageYLen(); }
    uint32_t rawImageCLen() const { return video_.rawImageCLen(); }

    bool configBitDepth(uint8_t bits) { return csi.configBitDepth(bits); }
    bool setMode(uint8_t mode, uint8_t bits = 10) { return sensor.SetMode(mode, bits); }
    bool setExposure(uint32_t us) { return sensor.SetExposure(us); }
    bool setGain(uint32_t mDb) { return sensor.SetGain(mDb); }
    bool setExposureGain(uint32_t us, uint32_t mDb) { return sensor.SetExposureGain(us, mDb); }
    uint32_t gainMdb() const { return sensor.GainMdb(); }

    bool startCapture();
    bool startStream();
    bool stop();

  private:
    bool configAddress(VideoFormat format);

    Video<Pipe2<&hdcmipp>> &video_;

    I2c1 i2c;
    Sccb<I2c1> sccb;
    Imx335 sensor;
    Csi1 csi;
};
