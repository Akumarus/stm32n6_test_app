#pragma once
#include "../../core/isp_base.hpp"
#include "../../macro.hpp"
#include "caps.hpp"
#include "crop.hpp"
#include "dcmipp.h"
#include "downsize.hpp"
#include "format.hpp"
#include "gamma.hpp"
#include "stm32n6xx_hal.h"
#include "stm32n6xx_hal_dcmipp.h"

template <DCMIPP_HandleTypeDef *Handle>
class Pipe3 final : public IspBase<Pipe3<Handle>> {
    friend class IspBase<Pipe3<Handle>>;
    static_assert(Handle != nullptr, "DCMIPP handle must not be null");
    static constexpr uint32_t Pipe = DCMIPP_PIPE2;
    using Caps = Stm32PipeCaps<Pipe>;

  public:
    static constexpr DCMIPP_HandleTypeDef *handle = Handle;
    static constexpr uint32_t pipeId = Pipe;

    /* Стадии постобработки */
    auto crop() requires(Caps::crop) { return ::Crop<Handle, Pipe>{}; }
    auto downsize() requires(Caps::downsize) { return ::Downsize<Handle, Pipe>{}; }
    auto format() requires(Caps::format) { return ::Format<Handle, Pipe>{}; }
    auto gamma() requires(Caps::gamma) { return ::Gamma<Handle, Pipe>{}; }

    bool enablePipe2(uint32_t addr)
    {
        RETURN_IF_TRUE((addr & 0xF) != 0);
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_CSI_EnableShare(Handle, DCMIPP_PIPE2) == HAL_OK);
        RETURN_IF_FALSE(HAL_DCMIPP_CSI_PIPE_Start(Handle, DCMIPP_PIPE2, DCMIPP_VIRTUAL_CHANNEL1,
                                                  addr, DCMIPP_MODE_CONTINUOUS) == HAL_OK);
        return true;
    }

    bool disablePipe2()
    {
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_CSI_DisableShare(Handle, DCMIPP_PIPE2) == HAL_OK);
        RETURN_IF_FALSE(HAL_DCMIPP_CSI_PIPE_Stop(Handle, DCMIPP_PIPE2, DCMIPP_VIRTUAL_CHANNEL1) ==
                        HAL_OK);
        return true;
    }

  private:
    bool configImpl(const IspTypes::Config &config)
    {
        config_ = config;
        RETURN_IF_FALSE(format().config(config_.wOut, config_.fmt));
        RETURN_IF_FALSE(crop().config(&config_.cs));
        RETURN_IF_FALSE(downsize().config(&config_.ds));
        return true;
    }

    bool enableImpl()
    {
        RETURN_IF_FALSE(crop().enable());
        RETURN_IF_FALSE(downsize().enable());
        return true;
    }

    bool disableImpl()
    {
        RETURN_IF_FALSE(crop().disable());
        RETURN_IF_FALSE(downsize().disable());
        RETURN_IF_FALSE(gamma().disable());
        return true;
    }

    IspTypes::Config config_{};
};
