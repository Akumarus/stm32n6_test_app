#pragma once
#include "../../core/isp_base.hpp"
#include "../../macro.hpp"
#include "caps.hpp"
#include "dcmipp.h"

template <DCMIPP_HandleTypeDef *Handle, uint32_t Pipe>
class Wb {
    static_assert(Handle != nullptr, "DCMIPP handle must not be null");
    static_assert(Stm32PipeCaps<Pipe>::wb, "White balance is available only on DCMIPP pipe 1");

  public:
    static bool config(const IspTypes::WBGain *gain, uint32_t exposure)
    {
        RETURN_IF_NULL(gain);

        DCMIPP_ExposureConfTypeDef wb{};

        const uint32_t exp = exposure ? exposure : 1000u;
        const auto combine = [exp](uint32_t wbMilli) -> uint32_t {
            const uint64_t value = (uint64_t(wbMilli) * exp + 500u) / 1000u;
            return uint32_t(value > 32000u ? 32000u : value);
        };

        const auto [shiftRed, multRed] = gain2ShiftMult(combine(gain->red));
        const auto [shiftGreen, multGreen] = gain2ShiftMult(combine(gain->green));
        const auto [shiftBlue, multBlue] = gain2ShiftMult(combine(gain->blue));

        wb.ShiftRed = shiftRed;
        wb.MultiplierRed = multRed;
        wb.ShiftGreen = shiftGreen;
        wb.MultiplierGreen = multGreen;
        wb.ShiftBlue = shiftBlue;
        wb.MultiplierBlue = multBlue;

        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_SetISPExposureConfig(Handle, Pipe, &wb) == HAL_OK);
        return true;
    }

    static bool enable()
    {
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_EnableISPExposure(Handle, Pipe) == HAL_OK);
        isEnable = true;
        return true;
    }

    static bool disable()
    {
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_DisableISPExposure(Handle, Pipe) == HAL_OK);
        isEnable = false;
        return true;
    }

    static bool isEnabled() { return isEnable; }

  private:
    static IspTypes::ShiftMult gain2ShiftMult(uint32_t milli)
    {
        CLAMP_VALUE(milli, 100u, 32000u);

        uint32_t v = (milli * 128u + 500u) / 1000u;
        uint8_t shift = 0;
        while (v > 255u) {
            v = (v + 1u) / 2u;
            shift++;
        }
        return {shift, static_cast<uint8_t>(v)};
    }

    static inline bool isEnable = false;
};
