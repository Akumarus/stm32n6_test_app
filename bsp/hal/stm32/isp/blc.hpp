#pragma once
#include "../../core/isp_base.hpp"
#include "../../macro.hpp"
#include "caps.hpp"
#include "dcmipp.h"

template <DCMIPP_HandleTypeDef *Handle, uint32_t Pipe>
class Blc {
    static_assert(Handle != nullptr, "DCMIPP handle must not be null");
    static_assert(Stm32PipeCaps<Pipe>::blc, "BLC is available only on DCMIPP pipe 1");

  public:
    static bool config(const IspTypes::BlackLevel *blackLevel)
    {
        RETURN_IF_NULL(blackLevel);

        DCMIPP_BlackLevelConfTypeDef blc{};
        blc.RedCompBlackLevel = blackLevel->red;
        blc.GreenCompBlackLevel = blackLevel->green;
        blc.BlueCompBlackLevel = blackLevel->blue;

        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_SetISPBlackLevelCalibrationConfig(Handle, Pipe, &blc) ==
                        HAL_OK);
        return true;
    }

    static bool enable()
    {
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_EnableISPBlackLevelCalibration(Handle, Pipe) == HAL_OK);
        isEnable = true;
        return true;
    }

    static bool disable()
    {
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_DisableISPBlackLevelCalibration(Handle, Pipe) == HAL_OK);
        isEnable = false;
        return true;
    }

    static bool isEnabled() { return isEnable; }

  private:
    static inline bool isEnable = false;
};
