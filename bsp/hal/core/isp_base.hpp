#pragma once
#include <cstdint>
#include "isp_config.hpp"

/* Формат, в котором DCMIPP pipe1 отдаёт кадр в VENC. */
enum class VideoFormat : uint8_t {
    Rgb565 = 0, /* DCMIPP отдаёт RGB565, RGB→YUV делает VENC */
    Yuv420 = 1, /* DCMIPP отдаёт YUV420_3 (YV12), VENC кодирует как есть */
};

/* Разрешение кадра, который сенсор выдаёт в ISP (ширина и высота). */
struct SensorModeGeometry
{
    uint32_t width;
    uint32_t height;
};

/* Размеры RAW-кадра сенсора, его активной области и выходного кадра плюс
   параметры кропа для выбранного режима сенсора/выхода. */
struct OutputResolution
{
    uint32_t sensorWidth;
    uint32_t sensorHeight;
    uint32_t activeStartX;
    uint32_t activeStartY;
    uint32_t activeWidth;
    uint32_t activeHeight;
    uint32_t width;
    uint32_t height;
    uint32_t cropWidth;
    uint32_t cropHeight;
    uint32_t cropStartX;
    uint32_t cropStartY;
};

/* Подбирает кроп и размеры выходного кадра под выбранный режим ISP. */
OutputResolution ResolveIspOutput(uint8_t outputMode, const SensorModeGeometry &geometry);

/* Подбирает кроп под произвольный выходной размер (например, для HDR). */
OutputResolution ResolveIspOutputForSize(uint32_t width, uint32_t height,
                                         const SensorModeGeometry &geometry);

template <class Derived>
class IspBase : public IspTypes {
  public:
    IspBase() = default;
    ~IspBase() = default;

    bool config(const Config &config) { return self().configImpl(config); }
    bool enable() { return self().enableImpl(); }
    bool disable() { return self().disableImpl(); }

  private:
    Derived &self() { return static_cast<Derived &>(*this); }
    const Derived &self() const { return static_cast<const Derived &>(*this); }
};
