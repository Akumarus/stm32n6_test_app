#pragma once
#include <cstdint>

/* Формат, в котором DCMIPP pipe1 отдаёт кадр в VENC. */
enum class VideoFormat : uint8_t {
    Rgb565 = 0, /* DCMIPP отдаёт RGB565, RGB→YUV делает VENC */
    Yuv420 = 1, /* DCMIPP отдаёт YUV420_3 (YV12), VENC кодирует как есть */
};
