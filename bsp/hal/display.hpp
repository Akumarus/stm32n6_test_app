#pragma once
#include <cstdint>

/* Встроенный LCD STM32N6570-DK: RK050HR18, 800x480, LTDC, RGB565.
   Слой 0 — видео, слой 1 — OSD-окно с телеметрией. */
class Display {
  public:
    static constexpr uint32_t Width = 800;
    static constexpr uint32_t Height = 480;
    static constexpr uint32_t BytesPerPixel = 2;

    static constexpr uint32_t OverlayX = 8;
    static constexpr uint32_t OverlayY = 8;
    static constexpr uint32_t OverlayWidth = 240;
    static constexpr uint32_t OverlayHeight = 120;
    static constexpr uint32_t OverlayBytesPerPixel = 2;

    static bool Init();
    static uint8_t *FrameBuffer();

    /* Два OSD-буфера для переключения без разрыва кадра. */
    static uint8_t *OverlayBuffer(uint32_t index);

  private:
    static inline uint8_t *frameBuffer = reinterpret_cast<uint8_t *>(0x91400000u);
    static inline uint8_t *overlayBuffers[2] = {
        reinterpret_cast<uint8_t *>(0x91600000u),
        reinterpret_cast<uint8_t *>(0x91610000u),
    };
};
