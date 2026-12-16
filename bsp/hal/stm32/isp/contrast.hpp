#pragma once
#include "../../core/isp_base.hpp"
#include "../../macro.hpp"
#include "caps.hpp"
#include "dcmipp.h"

template <DCMIPP_HandleTypeDef *Handle, uint32_t Pipe>
class Contrast {
    static_assert(Handle != nullptr, "DCMIPP handle must not be null");
    static_assert(Stm32PipeCaps<Pipe>::contrast, "Contrast is available only on DCMIPP pipe 1");

  public:
    static bool config(const IspTypes::Contrast *contrast)
    {
        RETURN_IF_NULL(contrast);

        const auto lum = [](uint8_t value) -> uint8_t {
            CLAMP_VALUE(value, uint8_t(0), uint8_t(0x3Fu));
            return value;
        };

        DCMIPP_ContrastConfTypeDef cfg{};
        cfg.LUM_0 = lum(contrast->lum[0]);
        cfg.LUM_32 = lum(contrast->lum[1]);
        cfg.LUM_64 = lum(contrast->lum[2]);
        cfg.LUM_96 = lum(contrast->lum[3]);
        cfg.LUM_128 = lum(contrast->lum[4]);
        cfg.LUM_160 = lum(contrast->lum[5]);
        cfg.LUM_192 = lum(contrast->lum[6]);
        cfg.LUM_224 = lum(contrast->lum[7]);
        cfg.LUM_256 = lum(contrast->lum[8]);

        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_SetISPCtrlContrastConfig(Handle, Pipe, &cfg) == HAL_OK);
        return true;
    }

    static bool enable()
    {
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_EnableISPCtrlContrast(Handle, Pipe) == HAL_OK);
        isEnable = true;
        return true;
    }

    static bool disable()
    {
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_DisableISPCtrlContrast(Handle, Pipe) == HAL_OK);
        isEnable = false;
        return true;
    }

    static bool isEnabled() { return isEnable; }

  private:
    static inline bool isEnable = false;
};
