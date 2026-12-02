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
    static bool StopStream();

    static void OnFrame() { frameReady = true; }
    static bool IsReady() { return frameReady; }

  private:
    static inline bool frameReady = false;
};