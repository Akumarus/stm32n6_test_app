#pragma once
#include "../hal/core/video_format.hpp"
#include "../hal/stm32/csi.hpp"
#include <cstdint>

class Cam {
  public:
    bool init() { return csi.init(); }
    bool configBitDepth(uint8_t bits) { return csi.configBitDepth(bits); }
    bool config(uint32_t addr, uint32_t width, uint32_t height, VideoFormat format);
    bool startCapture();
    bool startStream();
    bool stop();

  private:
    Csi1 csi;
};
