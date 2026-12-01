#pragma once
#include <cstdint>

class Csi {
  public:
    Csi() = delete;

    static bool Init();
    static bool StartStream(uint32_t addr);
    static bool StartCapture(uint32_t addr);
    static bool StopStream();

    static void OnFrame() { frameReady = true; }
    static bool IsReady() { return frameReady; }

  private:
    static inline bool frameReady = false;
};