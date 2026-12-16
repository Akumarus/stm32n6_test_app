#pragma once
#include "../../core/isp_base.hpp"
#include "../../macro.hpp"
#include "caps.hpp"
#include "dcmipp.h"

template <DCMIPP_HandleTypeDef *Handle, uint32_t Pipe>
class Format {
    static_assert(Handle != nullptr, "DCMIPP handle must not be null");
    static_assert(Stm32PipeCaps<Pipe>::format,
                  "Format is available only on DCMIPP pipe 1 and pipe 2");

  public:
    static bool config(uint32_t width, IspTypes::Out fmt)
    {
        RETURN_IF_ZERO(width);
        RETURN_IF_FALSE(fmt == IspTypes::Out::Rgb565 || fmt == IspTypes::Out::Yuv420);

        DCMIPP_PipeConfTypeDef pc = {};
        pc.FrameRate = DCMIPP_FRAME_RATE_ALL;
        pc.PixelPipePitch = (fmt == IspTypes::Out::Rgb565) ? width * 2u : width;
        pc.PixelPackerFormat = toHalFmt(fmt);

        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_SetConfig(Handle, Pipe, &pc) == HAL_OK);
        return true;
    }

  private:
    static uint32_t toHalFmt(IspTypes::Out fmt)
    {
        switch (fmt) {
            case IspTypes::Out::Rgb565: return DCMIPP_PIXEL_PACKER_FORMAT_RGB565_1;
            case IspTypes::Out::Yuv420: return DCMIPP_PIXEL_PACKER_FORMAT_YUV420_3;
            default: return DCMIPP_PIXEL_PACKER_FORMAT_RGB565_1;
        }
        return DCMIPP_PIXEL_PACKER_FORMAT_RGB565_1;
    }
};
