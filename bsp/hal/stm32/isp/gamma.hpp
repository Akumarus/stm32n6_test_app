#pragma once
#include "../../macro.hpp"
#include "caps.hpp"
#include "dcmipp.h"

template <DCMIPP_HandleTypeDef *Handle, uint32_t Pipe>
class Gamma {
    static_assert(Handle != nullptr, "DCMIPP handle must not be null");
    static_assert(Stm32PipeCaps<Pipe>::gamma,
                  "Gamma is available only on DCMIPP pipe 1 and pipe 2");

  public:
    static bool enable()
    {
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_EnableGammaConversion(Handle, Pipe) == HAL_OK);
        isEnable = true;
        return true;
    }

    static bool disable()
    {
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_DisableGammaConversion(Handle, Pipe) == HAL_OK);
        isEnable = false;
        return true;
    }

    static bool isEnabled() { return isEnable; }

  private:
    static inline bool isEnable = false;
};
