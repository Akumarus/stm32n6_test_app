#pragma once
#include "dcmipp.h"
#include "stm32n6xx_hal_dcmipp.h"
#include "video_format.hpp"
#include <cstdint>

class Csi {
  public:
    Csi() = delete;

    static bool Init();
    static bool StartStream(uint32_t addr);
    static bool StartCapture(const DCMIPP_FullPlanarDstAddressTypeDef &a);
    static bool StartCaptureRgb(uint32_t addr);
    static bool StartCaptureContinuous(const DCMIPP_FullPlanarDstAddressTypeDef &a);
    static bool StopStream();

    /* Живое превью через pipe2: RGB565 прямо в framebuffer LCD. */
    static bool StartPreview(uint32_t addr, uint32_t outW, uint32_t outH,
                             uint32_t inW, uint32_t inH);
    static bool StopPreview();

    /* Настройка выхода pipe1: crop по вертикали + downsize + pitch + формат. */
    static bool SetVideoMode(uint32_t outW, uint32_t outH,
                             uint32_t inW, uint32_t inH,
                             uint32_t cropVStart, uint32_t cropVSize,
                             VideoFormat format);
    /* 10 или 12 бит на входе CSI. */
    static bool SetBitDepth(uint8_t bits);

    /* Баланс белого: усиления в тысячных долях (1000 = x1.0). */
    static bool SetWhiteBalance(uint32_t rMilli, uint32_t gMilli, uint32_t bMilli);

    static void OnFrame() { frameReady = true; }
    static bool IsReady() { return frameReady; }

    /* Счётчики кадров для OSD. Вызываются из прерываний DCMIPP/CSI. */
    static void OnPreviewFrame() { ++previewFrames; }
    static void OnSensorFrame() { ++sensorFrames; }

    /* Забирает накопленное значение и обнуляет счётчик. */
    static uint32_t TakePreviewFrames() { return Take(previewFrames); }
    static uint32_t TakeSensorFrames() { return Take(sensorFrames); }

  private:
    static uint32_t Take(volatile uint32_t &counter)
    {
        const uint32_t primask = __get_PRIMASK();
        __disable_irq();
        const uint32_t value = counter;
        counter = 0;
        __set_PRIMASK(primask);
        return value;
    }

    static inline bool frameReady = false;
    static inline volatile uint32_t previewFrames = 0;
    static inline volatile uint32_t sensorFrames = 0;
};