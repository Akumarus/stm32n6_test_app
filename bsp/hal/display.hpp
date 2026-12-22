#pragma once
#include <cstdint>

class Display {
  public:
    static constexpr uint32_t Width = 800;
    static constexpr uint32_t Height = 480;
    static constexpr uint32_t BytesPerPixel = 2;

    /* Слой OSD/меню — полноэкранный ARGB8888 (альфа 0 = прозрачно). */
    static constexpr uint32_t OverlayWidth = Width;
    static constexpr uint32_t OverlayHeight = Height;
    static constexpr uint32_t OverlayBytes = OverlayWidth * OverlayHeight * 4u;

    static bool Init();
    static uint8_t *FrameBuffer();

    /* Задний буфер ARGB-слоя для отрисовки; PresentOverlay() показывает его. */
    static uint8_t *OverlayBackBuffer();
    static bool PresentOverlay();

    /* Переключить слой видео на другой буфер (для софт-HDR). */
    static bool ShowVideoBuffer(void *buffer);

    /* Буферы для софт-HDR: снапшот длинной экспозиции и два результата. */
    static uint8_t *HdrLongBuffer();
    static uint8_t *HdrCombineBuffer(uint32_t index);

  private:
    static constexpr uint32_t VideoFrameBytes = Width * Height * BytesPerPixel;
    static constexpr uint32_t OverlayBufferCount = 2;

    static constexpr uintptr_t VideoBufferAddress = 0x91400000u;
    static constexpr uintptr_t HdrLongBufferAddress = 0x914C0000u;
    static constexpr uintptr_t HdrCombineBufferAddress[2] = {
        0x91580000u,
        0x91640000u,
    };
    static constexpr uintptr_t OverlayBufferAddress[OverlayBufferCount] = {
        0x91800000u,
        0x91A00000u,
    };

    static inline uint32_t overlayFrontIndex = 0;

    static uint32_t *OverlayBuffer(uint32_t index);

    static_assert(OverlayBufferAddress[1] - OverlayBufferAddress[0] >= OverlayBytes,
                  "overlay buffers overlap");
    static_assert(HdrLongBufferAddress - VideoBufferAddress >= VideoFrameBytes,
                  "HDR long buffer overlaps video buffer");
    static_assert(HdrCombineBufferAddress[0] - HdrLongBufferAddress >= VideoFrameBytes,
                  "HDR combine buffer overlaps long buffer");
    static_assert(HdrCombineBufferAddress[1] - HdrCombineBufferAddress[0] >= VideoFrameBytes,
                  "HDR combine buffers overlap");
    static_assert(OverlayBufferAddress[0] - HdrCombineBufferAddress[1] >= VideoFrameBytes,
                  "overlay overlaps HDR combine buffer");
};
