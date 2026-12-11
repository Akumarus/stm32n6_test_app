#pragma once
#include "dcmipp.h"
#include "stm32n6xx_hal_dcmipp.h"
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

    /* Живое превью через pipe2 вынесено в Isp: startPreview()/stopPreview(). */

    static bool SetBitDepth(uint8_t bits);

    static void OnFrame() { frameReady = true; }
    static bool IsReady() { return frameReady; }

    static void OnPreviewFrame() { ++previewFrames; }
    static void OnSensorFrame() { ++sensorFrames; }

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