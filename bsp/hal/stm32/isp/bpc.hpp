#pragma once
#include "../../macro.hpp"
#include "caps.hpp"
#include "dcmipp.h"

template <DCMIPP_HandleTypeDef *Handle, uint32_t Pipe>
class Bpc {
    static_assert(Handle != nullptr, "DCMIPP handle must not be null");
    static_assert(Stm32PipeCaps<Pipe>::bpc, "BPC is available only on DCMIPP pipe 1");

  public:
    static bool config(uint32_t strength)
    {
        CLAMP_VALUE(strength, 0u, 7u);
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_SetISPBadPixelRemovalConfig(Handle, Pipe, strength) ==
                        HAL_OK);
        currentStrength = strength;
        return true;
    }

    static bool enable()
    {
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_EnableISPBadPixelRemoval(Handle, Pipe) == HAL_OK);
        isEnable = true;
        return true;
    }

    static bool disable()
    {
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_DisableISPBadPixelRemoval(Handle, Pipe) == HAL_OK);
        isEnable = false;
        return true;
    }

    static bool readCount(uint32_t *count)
    {
        RETURN_IF_NULL(count);
        if (HAL_DCMIPP_PIPE_GetISPRemovedBadPixelCounter(Handle, Pipe, count) == HAL_OK)
            return true;
        /* Читаем регистр напрямую, если HAL отказал из-за состояния драйвера. */
        *count = READ_REG(Handle->Instance->P1BPRSR) & DCMIPP_P1BPRSR_BADCNT;
        return true;
    }

    static bool isEnabled()
    {
        return HAL_DCMIPP_PIPE_IsEnabledISPBadPixelRemoval(Handle, Pipe) != 0u;
    }

    static uint32_t strength()
    {
        return HAL_DCMIPP_PIPE_GetISPBadPixelRemovalConfig(Handle, Pipe);
    }

  private:
    static inline bool isEnable = false;
    static inline uint32_t currentStrength = 0;
};
