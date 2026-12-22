#include "display.hpp"
#include "../macro.hpp"
#include "p_ltdc.hpp"
#include <cstring>

bool Display::Init()
{
    uint8_t *const videoBuffer = FrameBuffer();

    memset(videoBuffer, 0, VideoFrameBytes);
    memset(HdrLongBuffer(), 0, VideoFrameBytes);
    memset(HdrCombineBuffer(0), 0, VideoFrameBytes);
    memset(HdrCombineBuffer(1), 0, VideoFrameBytes);
    for (uint32_t index = 0; index < OverlayBufferCount; ++index)
        memset(OverlayBuffer(index), 0, OverlayBytes);

    const PLtdc::Layer video = {
        0, 0, 0, Width, Height, LTDC_PIXEL_FORMAT_RGB565, videoBuffer
    };
    overlayFrontIndex = 0;
    const PLtdc::Layer overlay = {
        1, 0, 0, OverlayWidth, OverlayHeight, LTDC_PIXEL_FORMAT_ARGB8888,
        OverlayBuffer(overlayFrontIndex)
    };

    RETURN_IF_FALSE(PLtdc::Init(LTDC_PIXEL_FORMAT_RGB565, LTDC_PIXEL_FORMAT_ARGB8888, Width,
                                Height));
    RETURN_IF_FALSE(PLtdc::InitBackground(video));
    RETURN_IF_FALSE(PLtdc::InitForeground(overlay));

    return true;
}

uint8_t *Display::FrameBuffer()
{
    return reinterpret_cast<uint8_t *>(VideoBufferAddress);
}

uint32_t *Display::OverlayBuffer(uint32_t index)
{
    return reinterpret_cast<uint32_t *>(OverlayBufferAddress[index % OverlayBufferCount]);
}

uint8_t *Display::OverlayBackBuffer()
{
    return reinterpret_cast<uint8_t *>(OverlayBuffer((overlayFrontIndex + 1u) % OverlayBufferCount));
}

bool Display::PresentOverlay()
{
    const uint32_t index = (overlayFrontIndex + 1u) % OverlayBufferCount;
    RETURN_IF_FALSE(PLtdc::SetLayerAddress(1, OverlayBuffer(index), false));
    RETURN_IF_FALSE(PLtdc::ReloadLayer(1));

    overlayFrontIndex = index;
    return true;
}

bool Display::ShowVideoBuffer(void *buffer)
{
    RETURN_IF_NULL(buffer);
    RETURN_IF_FALSE(PLtdc::SetLayerAddress(0, buffer, false));
    RETURN_IF_FALSE(PLtdc::ReloadLayer(0));
    return true;
}

uint8_t *Display::HdrLongBuffer()
{
    return reinterpret_cast<uint8_t *>(HdrLongBufferAddress);
}

uint8_t *Display::HdrCombineBuffer(uint32_t index)
{
    return reinterpret_cast<uint8_t *>(HdrCombineBufferAddress[index % 2u]);
}
