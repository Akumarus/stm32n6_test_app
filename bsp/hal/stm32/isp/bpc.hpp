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
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_GetISPRemovedBadPixelCounter(Handle, Pipe, count) ==
                        HAL_OK);
        return true;
    }

    static bool setAuto(bool on)
    {
        autoEnable = on;
        autoLpf = 0;

        if (on)
            return config(0);

        return true;
    }

    static bool autoStep(uint32_t gainMdb)
    {
        if (!autoEnable || !isEnable)
            return false;

        uint32_t bad = 0;
        if (!readCount(&bad))
            return false;

        if (autoLpf == 0)
            autoLpf = bad;
        else
            autoLpf = (autoLpf * 3u + bad) / 4u;

        /* Нет ни одного исправленного пикселя — нет причин усиливать фильтр.
           Иначе на чистой матрице STRENGTH уходит в максимум и начинает
           «исправлять» тонкие светлые линии и края объектов. */
        if (autoLpf == 0)
            return false;

        uint32_t gainCode = gainMdb / 300u;
        CLAMP_VALUE(gainCode, 0u, 100u);

        /* Чем выше gain, тем больше шумных «плохих» пикселей допустимо. */
        const uint32_t maxBad = 100u + gainCode * 4u;
        const uint32_t minBad = 30u + gainCode;
        const uint32_t maxStrength = 3u + gainCode / 50u; /* 3..5, не 7 */

        uint32_t strength = currentStrength;
        if (autoLpf > maxBad && strength > 0u)
            --strength;
        else if (autoLpf < minBad && strength < maxStrength)
            ++strength;

        if (strength == currentStrength)
            return false;

        return config(strength);
    }

    static bool isEnabled() { return isEnable; }
    static bool autoEnabled() { return autoEnable; }
    static uint32_t strength() { return currentStrength; }

  private:
    static inline bool isEnable = false;
    static inline bool autoEnable = false;
    static inline uint32_t autoLpf = 0;
    static inline uint32_t currentStrength = 0;
};
