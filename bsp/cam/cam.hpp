#pragma once
#include "../hal/core/video_format.hpp"
#include "../hal/stm32/csi.hpp"
#include "../hal/stm32/i2c.hpp"
#include "../imx335/imx335.hpp"
#include "../sccb/sccb.hpp"
#include <cstdint>

class Cam {
  public:
    Cam() : sccb(i2c), sensor(sccb) {}

    bool init();
    bool configBitDepth(uint8_t bits) { return csi.configBitDepth(bits); }
    bool setMode(uint8_t mode, uint8_t bits = 10) { return sensor.SetMode(mode, bits); }
    bool setExposure(uint32_t us) { return sensor.SetExposure(us); }
    bool setGain(uint32_t mDb) { return sensor.SetGain(mDb); }
    bool setExposureGain(uint32_t us, uint32_t mDb) { return sensor.SetExposureGain(us, mDb); }
    uint32_t gainMdb() const { return sensor.GainMdb(); }
    bool config(uint32_t addr, uint32_t width, uint32_t height, VideoFormat format);
    bool startCapture();
    bool startStream();
    bool stop();

  private:
    I2c1 i2c;
    Sccb<I2c1> sccb;
    Imx335 sensor;
    Csi1 csi;
};
