#pragma once
#include <cstdint>

/* Встроенный LCD STM32N6570-DK: RK050HR18, 800x480, LTDC, RGB565. */
class Display {
  public:
    static constexpr uint32_t Width = 800;
    static constexpr uint32_t Height = 480;
    static constexpr uint32_t BytesPerPixel = 2;

    static bool Init();
    static uint8_t *FrameBuffer();

  private:
    static inline uint8_t *frameBuffer = reinterpret_cast<uint8_t *>(0x91400000u);
};
