#pragma once
#include "../hal/core/isp_base.hpp"
#include "../hal/stm32/csi.hpp"
#include "../hal/stm32/i2c.hpp"
#include "../imx335/imx335.hpp"
#include "../macro.hpp"
#include "../sccb/sccb.hpp"
#include <cstdint>

class Cam {
  public:
    Cam() : sccb(i2c), sensor(sccb) {}

    bool init();
    void setFrameSize(uint32_t w, uint32_t h);
    uint32_t width() const { return frameWidth; }
    uint32_t height() const { return frameHeight; }
    uint8_t *frameBuffer() { return frameBuffer_; }
    uint32_t rawImageYLen() const { return yLen; }
    uint32_t rawImageCLen() const { return cLen; }
    uint32_t rawImageAddr() const { return uint32_t(uintptr_t(frameBuffer_)); }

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

    /* Подготавливает кадр и конфигурацию ISP под выбранный режим. */
    bool configureVideoMode(const OutputResolution &res, VideoFormat format, IspTypes::Config &cfg);

    /* Конфигурация превью-трубы: RGB565 для LCD, вертикальный кроп. */
    bool configurePreviewMode(uint32_t outW, uint32_t outH, uint32_t inW, uint32_t inH,
                              IspTypes::Config &cfg);

  private:
    static void fillModeConfig(IspTypes::Config &cfg, uint32_t inW, uint32_t inH, uint32_t outW,
                               uint32_t outH, uint32_t cropStart, uint32_t cropSize,
                               IspTypes::Out fmt);

    I2c1 i2c;
    Sccb<I2c1> sccb;
    Imx335 sensor;
    Csi1 csi;

    uint8_t *frameBuffer_ = reinterpret_cast<uint8_t *>(0x90000000u);
    uint32_t frameWidth = 640;
    uint32_t frameHeight = 480;
    uint32_t yLen = frameWidth * frameHeight;
    uint32_t cLen = yLen / 4;
};
