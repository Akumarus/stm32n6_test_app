#include "display.hpp"
#include "../macro.hpp"
#include "p_ltdc.hpp"
#include <cstring>

bool Display::Init()
{
    uint8_t *const videoBuffer = FrameBuffer();

    memset(videoBuffer, 0, VideoFrameBytes);
    for (uint32_t index = 0; index < OverlayBufferCount; ++index)
        memset(OverlayBuffer(index), 0, OverlayBufferBytes);

    const PLtdc::Layer video = {
        0, 0, 0, Width, Height, videoBuffer
    };
    const PLtdc::Layer overlay = {
        1, OverlayX, OverlayY, OverlayWidth, OverlayHeight, OverlayBuffer(0)
    };

    RETURN_IF_FALSE(PLtdc::Init(LTDC_PIXEL_FORMAT_RGB565, Width, Height));
    RETURN_IF_FALSE(PLtdc::InitBackground(video));
    RETURN_IF_FALSE(PLtdc::InitForeground(overlay));

    return true;
}

uint8_t *Display::FrameBuffer()
{
    return reinterpret_cast<uint8_t *>(VideoBufferAddress);
}

uint16_t *Display::OverlayBuffer(uint32_t index)
{
    return reinterpret_cast<uint16_t *>(OverlayBufferAddress[index % OverlayBufferCount]);
}

bool Display::UpdateOverlay(const uint16_t *source)
{
    const uint32_t index = (overlayFrontIndex + 1u) % OverlayBufferCount;
    uint16_t *destination = OverlayBuffer(index);

    memcpy(destination, source, OverlayBufferBytes);

    return PresentOverlayBuffer(index);
}

bool Display::PresentOverlayBuffer(uint32_t index)
{
    if (index >= OverlayBufferCount)
        return false;

    RETURN_IF_FALSE(PLtdc::SetLayerAddress(1, OverlayBuffer(index), false));
    RETURN_IF_FALSE(PLtdc::ReloadLayer(1));

    overlayFrontIndex = index;
    return true;
}
