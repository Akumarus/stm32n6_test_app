#pragma once
#include "../../core/isp_base.hpp"
#include "../../macro.hpp"
#include "dcmipp.h"

template <DCMIPP_HandleTypeDef *Handle, uint32_t Pipe>
class Crop {
    static_assert(Handle != nullptr, "DCMIPP handle must not be null");
    static_assert(Pipe == DCMIPP_PIPE0 || Pipe == DCMIPP_PIPE1 || Pipe == DCMIPP_PIPE2,
                  "Invalid DCMIPP pipe");

  public:
    using Config = IspTypes::CropSize;

    static bool config(const Config *cropSize)
    {
        RETURN_IF_NULL(cropSize);

        RETURN_IF_ZERO(cropSize->hSize);
        RETURN_IF_ZERO(cropSize->vSize);

        DCMIPP_CropConfTypeDef crop = {};
        crop.HStart = cropSize->hStart;
        crop.VStart = cropSize->vStart;
        crop.HSize = cropSize->hSize;
        crop.VSize = cropSize->vSize;
        crop.PipeArea = DCMIPP_POSITIVE_AREA;

        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_SetCropConfig(Handle, Pipe, &crop) == HAL_OK);
        return true;
    }

    static bool enable()
    {
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_EnableCrop(Handle, Pipe) == HAL_OK);
        isEnable = true;
        return true;
    }

    static bool disable()
    {
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_DisableCrop(Handle, Pipe) == HAL_OK);
        isEnable = false;
        return true;
    }

    static bool isEnabled() { return isEnable; }

  private:
    static inline bool isEnable = false;
};
