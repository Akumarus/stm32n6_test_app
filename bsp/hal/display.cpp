#include "display.hpp"
#include "p_ltdc.hpp"
#include "stm32n6xx_hal.h"
#include <cstring>

bool Display::Init()
{
    memset(frameBuffer, 0, Width * Height * BytesPerPixel);
    memset(overlayBuffers[0], 0, OverlayWidth * OverlayHeight * OverlayBytesPerPixel);
    memset(overlayBuffers[1], 0, OverlayWidth * OverlayHeight * OverlayBytesPerPixel);

    if (!PLtdc::Init(Width, Height, LTDC_PIXEL_FORMAT_RGB565, uint32_t(uintptr_t(frameBuffer))))
        return false;

    if (!PLtdc::InitOverlay(OverlayX, OverlayY, OverlayWidth, OverlayHeight,
                            LTDC_PIXEL_FORMAT_RGB565, uint32_t(uintptr_t(overlayBuffers[0]))))
        return false;

    return true;
}

uint8_t *Display::FrameBuffer() { return frameBuffer; }

uint8_t *Display::OverlayBuffer(uint32_t index) { return overlayBuffers[index & 1u]; }
