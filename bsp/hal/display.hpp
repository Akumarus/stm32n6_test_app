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

    /* Переключить слой видео на другой буфер (для аппаратного HDR). */
    static bool ShowVideoBuffer(void *buffer);

    /* Буферы для аппаратного HDR (кэшируемая область PSRAM):
       два буфера захвата каналов и два буфера результата слияния. */
    static constexpr uint32_t HdrFrameBytes = Width * Height * BytesPerPixel;
    static uint8_t *HdrCaptureBuffer(uint32_t index);
    static uint8_t *HdrOutputBuffer(uint32_t index);

  private:
    static constexpr uint32_t VideoFrameBytes = Width * Height * BytesPerPixel;
    static constexpr uint32_t OverlayBufferCount = 2;

    static constexpr uintptr_t VideoBufferAddress = 0x91400000u;
    static constexpr uintptr_t OverlayBufferAddress[OverlayBufferCount] = {
        0x91800000u,
        0x91A00000u,
    };
    static constexpr uintptr_t HdrCaptureAddress[2] = {
        0x91C00000u,
        0x91CC0000u,
    };
    static constexpr uintptr_t HdrOutputAddress[2] = {
        0x91D80000u,
        0x91E40000u,
    };

    static inline uint32_t overlayFrontIndex = 0;

    static uint32_t *OverlayBuffer(uint32_t index);

    static_assert(OverlayBufferAddress[0] - VideoBufferAddress >= VideoFrameBytes,
                  "overlay overlaps video buffer");
    static_assert(OverlayBufferAddress[1] - OverlayBufferAddress[0] >= OverlayBytes,
                  "overlay buffers overlap");
    static_assert(HdrCaptureAddress[0] >= 0x91C00000u &&
                      HdrCaptureAddress[1] - HdrCaptureAddress[0] >= HdrFrameBytes,
                  "HDR capture buffers overlap");
    static_assert(HdrOutputAddress[0] - HdrCaptureAddress[1] >= HdrFrameBytes &&
                      HdrOutputAddress[1] - HdrOutputAddress[0] >= HdrFrameBytes,
                  "HDR output buffers overlap");
    static_assert(HdrOutputAddress[1] + HdrFrameBytes <= 0x92000000u,
                  "HDR buffers exceed PSRAM");
};
