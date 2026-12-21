#pragma once
#include <cstdint>

class PeriodTimer {
  public:
    constexpr explicit PeriodTimer(uint32_t periodMs) : periodMs_(periodMs) {}

    void Reset(uint32_t nowMs) { lastMs_ = nowMs; }

    bool Take(uint32_t nowMs)
    {
        if (nowMs - lastMs_ < periodMs_)
            return false;
        lastMs_ = nowMs;
        return true;
    }

  private:
    uint32_t periodMs_;
    uint32_t lastMs_ = 0;
};
