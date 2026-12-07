#pragma once
#include <cstdint>

extern "C" {
#include "jpegencapi.h"
}

/* JPEG-кодирование через VENC (аппаратный видеокодер STM32N6).
   На вход подаются три плоскости YUV 4:2:0, которые пишет DCMIPP
   (PIXEL_PACKER_FORMAT_YUV420_3). */
class Jpeg {
  public:
    Jpeg() = default;
    ~Jpeg();

    bool Init(uint32_t width, uint32_t height, uint32_t quality);
    uint32_t Encode(const uint8_t *y, const uint8_t *cb, const uint8_t *cr, uint8_t *out,
                    uint32_t outSize);
    uint32_t LastError() const { return lastError; }

  private:
    JpegEncInst instance = nullptr;
    JpegEncCfg cfg = {};
    JpegEncIn in = {};
    JpegEncOut outInfo = {};
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t lastError = 0;
};
