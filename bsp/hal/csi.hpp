#pragma once
#include <cstdint>

class Csi {
  public:
    Csi() {};
    ~Csi() {};

    static bool StartStream(uint32_t addr);
    static bool StartCapture(uint32_t addr);
    static bool StopStream(void);

    static inline void SetFrameReady(bool state) { frameReady = state; }
    static inline bool GetFrameReady(void) { return frameReady; }

  private:
    static inline bool frameReady = false;
};