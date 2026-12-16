#pragma once
#include "../../core/isp_base.hpp"
#include "../../macro.hpp"
#include "caps.hpp"
#include "dcmipp.h"
#include <cmath>

template <DCMIPP_HandleTypeDef *Handle, uint32_t Pipe>
class Downsize {
    static_assert(Handle != nullptr, "DCMIPP handle must not be null");
    static_assert(Stm32PipeCaps<Pipe>::downsize,
                  "Downsize is available only on DCMIPP pipe 1 and pipe 2");

  public:
    using Config = IspTypes::DownSize;

    static bool config(const Config *downSize)
    {
        RETURN_IF_NULL(downSize);

        RETURN_IF_ZERO(downSize->hOut);
        RETURN_IF_ZERO(downSize->vOut);
        RETURN_IF_ZERO(downSize->hInp);
        RETURN_IF_ZERO(downSize->vInp);

        DCMIPP_DownsizeTypeDef ds = {};
        ds.HRatio = (uint32_t)(((float)downSize->hInp / (float)downSize->hOut) * 8192.F);
        ds.VRatio = (uint32_t)(((float)downSize->vInp / (float)downSize->vOut) * 8192.F);
        ds.HSize = downSize->hOut;
        ds.VSize = downSize->vOut;
        ds.HDivFactor = (uint32_t)std::floor((1024.F * 8192.F - 1.F) / (float)ds.HRatio);
        ds.VDivFactor = (uint32_t)std::floor((1024.F * 8192.F - 1.F) / (float)ds.VRatio);

        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_SetDownsizeConfig(Handle, Pipe, &ds) == HAL_OK);
        return true;
    }

    static bool enable()
    {
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_EnableDownsize(Handle, Pipe) == HAL_OK);
        isEnable = true;
        return true;
    }

    static bool disable()
    {
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_DisableDownsize(Handle, Pipe) == HAL_OK);
        isEnable = false;
        return true;
    }

    static bool isEnabled() { return isEnable; }

  private:
    static inline bool isEnable = false;
};
