#include "isp_base.hpp"

namespace {

uint32_t RoundDownEven(uint32_t v) { return v & ~1u; }

/* Вписывает прямоугольник с соотношением сторон outW:outH в активную
   область сенсора, выравнивая размеры и начало по чётности (Bayer). */
void FitCrop(uint32_t activeW, uint32_t activeH, uint32_t outW, uint32_t outH,
             uint32_t &cropW, uint32_t &cropH)
{
    uint32_t w = activeW;
    uint32_t h = uint32_t(((uint64_t)activeW * outH + outW / 2u) / outW);
    if (h > activeH) {
        h = activeH;
        w = uint32_t(((uint64_t)activeH * outW + outH / 2u) / outH);
    }
    if (w > activeW)
        w = activeW;
    if (h > activeH)
        h = activeH;
    w = RoundDownEven(w);
    h = RoundDownEven(h);
    if (w < 2u)
        w = 2u;
    if (h < 2u)
        h = 2u;
    cropW = w;
    cropH = h;
}

} // namespace

OutputResolution ResolveIspOutput(uint8_t outputMode, const SensorModeGeometry &geometry)
{
    OutputResolution res{};
    res.sensorWidth = geometry.width;
    res.sensorHeight = geometry.height;
    res.activeStartX = 0;
    res.activeStartY = 0;
    res.activeWidth = geometry.width;
    res.activeHeight = geometry.height;

    switch (outputMode) {
        case 3:
            res.width = 2560;
            res.height = 1440;
            break;
        case 2:
            res.width = 1920;
            res.height = 1080;
            break;
        case 1:
            res.width = 1280;
            res.height = 720;
            break;
        default:
            res.width = 640;
            res.height = 480;
            break;
    }

    FitCrop(res.activeWidth, res.activeHeight, res.width, res.height, res.cropWidth,
            res.cropHeight);
    res.cropStartX = (res.activeStartX + (res.activeWidth - res.cropWidth) / 2u) & ~1u;
    res.cropStartY = (res.activeStartY + (res.activeHeight - res.cropHeight) / 2u) & ~1u;
    return res;
}
