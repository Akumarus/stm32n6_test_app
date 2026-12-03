#pragma once
#include "jpeg.h"
#include <cstdint>

/* JPEG-кодирование кадра YUV 4:2:0 из трёх плоскостей (Y, Cb, Cr),
   которые пишет DCMIPP (PIXEL_PACKER_FORMAT_YUV420_3). */
class Jpeg {
  public:
    bool Init(uint32_t w, uint32_t h, uint32_t quality);
    uint32_t Encode(const uint8_t *y, const uint8_t *cb, const uint8_t *cr, uint8_t *out,
                    uint32_t outSize);
    uint32_t LastError() const { return lastError; }

    void NextChunk();

  private:
    void PackRow(uint32_t row);
    void Recover();

    static constexpr uint32_t MaxWidth = 2560;
    static constexpr uint32_t RowBytesMax = (MaxWidth / 16) * 384;

    JPEG_ConfTypeDef conf = {};
    uint32_t width = 0, height = 0;
    uint32_t rowBytes = 0, row = 0, rows = 0;
    uint32_t lastError = 0;
    const uint8_t *Y = nullptr, *Cb = nullptr, *Cr = nullptr;
    static inline uint8_t chunk[RowBytesMax] __attribute__((aligned(32)));
};