#pragma once
#include "../../macro.hpp"
#include "caps.hpp"
#include "dcmipp.h"

template <DCMIPP_HandleTypeDef *Handle, uint32_t Pipe>
class Rgb2Yuv {
    static_assert(Handle != nullptr, "DCMIPP handle must not be null");
    static_assert(Stm32PipeCaps<Pipe>::rgb2yuv, "RGB2YUV is available only on DCMIPP pipe 1");

  public:
    static bool config()
    {
        const auto n10 = [](uint32_t val) { return ((val) ^ 0x7FF) + 1; };
        DCMIPP_ColorConversionConfTypeDef yuv = {};
        yuv.ClampOutputSamples = ENABLE;
        yuv.OutputSamplesType = DCMIPP_CLAMP_YUV;
        yuv.RR = n10(26);
        yuv.RG = n10(87);
        yuv.RB = 112;
        yuv.RA = 128;
        yuv.GR = 47;
        yuv.GG = 157;
        yuv.GB = 16;
        yuv.GA = 16;
        yuv.BR = 112;
        yuv.BG = n10(102);
        yuv.BB = n10(10);
        yuv.BA = 128;

        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_SetYUVConversionConfig(Handle, Pipe, &yuv) == HAL_OK);
        return true;
    }

    static bool enable()
    {
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_EnableYUVConversion(Handle, Pipe) == HAL_OK);
        isEnable = true;
        return true;
    }

    static bool disable()
    {
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_DisableYUVConversion(Handle, Pipe) == HAL_OK);
        isEnable = false;
        return true;
    }

    static bool isEnabled() { return isEnable; }

  private:
    static inline bool isEnable = false;
};
