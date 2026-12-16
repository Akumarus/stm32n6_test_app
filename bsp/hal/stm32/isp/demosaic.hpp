#pragma once
#include "../../core/isp_base.hpp"
#include "../../macro.hpp"
#include "caps.hpp"
#include "dcmipp.h"

template <DCMIPP_HandleTypeDef *Handle, uint32_t Pipe>
class Demosaic {
    static_assert(Handle != nullptr, "DCMIPP handle must not be null");
    static_assert(Stm32PipeCaps<Pipe>::demosaic, "Demosaic is available only on DCMIPP pipe 1");

  public:
    static bool config(IspTypes::Inp inp)
    {
        DCMIPP_RawBayer2RGBConfTypeDef bayer{};
        bayer.RawBayerType = toHalRgb(inp);
        bayer.VLineStrength = DCMIPP_RAWBAYER_ALGO_STRENGTH_8;
        bayer.HLineStrength = DCMIPP_RAWBAYER_ALGO_STRENGTH_8;
        bayer.PeakStrength = DCMIPP_RAWBAYER_ALGO_STRENGTH_4;
        bayer.EdgeStrength = DCMIPP_RAWBAYER_ALGO_STRENGTH_16;

        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_SetISPRawBayer2RGBConfig(Handle, Pipe, &bayer) == HAL_OK);
        return true;
    }

    static bool enable()
    {
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_EnableISPRawBayer2RGB(Handle, Pipe) == HAL_OK);
        isEnable = true;
        return true;
    }

    static bool disable()
    {
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_DisableISPRawBayer2RGB(Handle, Pipe) == HAL_OK);
        isEnable = false;
        return true;
    }

    static bool isEnabled() { return isEnable; }

  private:
    static uint32_t toHalRgb(IspTypes::Inp inp)
    {
        switch (inp) {
            case IspTypes::Inp::Rggb: return DCMIPP_RAWBAYER_RGGB;
            case IspTypes::Inp::Grbg: return DCMIPP_RAWBAYER_GRBG;
            case IspTypes::Inp::Gbrg: return DCMIPP_RAWBAYER_GBRG;
            case IspTypes::Inp::Bggr: return DCMIPP_RAWBAYER_BGGR;
        }
        return DCMIPP_RAWBAYER_RGGB;
    }

    static inline bool isEnable = false;
};
