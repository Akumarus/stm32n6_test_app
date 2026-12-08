#pragma once
#include <cstdint>

class Display {
  public:
    static constexpr uint32_t Width = 800;
    static constexpr uint32_t Height = 480;
    static constexpr uint32_t BytesPerPixel = 2;

    static constexpr uint32_t OverlayWidth = 240;
    static constexpr uint32_t OverlayHeight = 120;
    static constexpr uint32_t OverlayBufferBytes = OverlayWidth * OverlayHeight * BytesPerPixel;

    static bool Init();
    static uint8_t *FrameBuffer();
    static bool UpdateOverlay(const uint16_t *source);

  private:
    static constexpr uint32_t VideoFrameBytes = Width * Height * BytesPerPixel;
    static constexpr uint32_t OverlayX = 8;
    static constexpr uint32_t OverlayY = 8;
    static constexpr uint32_t OverlayBufferCount = 2;

    static constexpr uintptr_t VideoBufferAddress = 0x91400000u;
    static constexpr uintptr_t OverlayBufferAddress[OverlayBufferCount] = {
        0x91600000u,
        0x91610000u,
    };

    static inline uint32_t overlayFrontIndex = 0;

    static uint16_t *OverlayBuffer(uint32_t index);
    static bool PresentOverlayBuffer(uint32_t index);

    static_assert(OverlayBufferAddress[1] - OverlayBufferAddress[0] >= OverlayBufferBytes,
                  "overlay buffers overlap");
};
