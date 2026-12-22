#pragma once
#include "stm32n6xx_hal.h"
#include <cstdint>

class Critical {
  public:
    Critical() : primask_(__get_PRIMASK()) { __disable_irq(); }
    ~Critical() { __set_PRIMASK(primask_); }

    Critical(const Critical &) = delete;
    Critical &operator=(const Critical &) = delete;

  private:
    uint32_t primask_;
};