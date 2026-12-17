#pragma once
#include "../../core/isp_base.hpp"
#include "../../macro.hpp"
#include "caps.hpp"
#include "crop.hpp"
#include "dcmipp.h"

template <DCMIPP_HandleTypeDef *Handle>
class Pipe1 final : public IspBase<Pipe1<Handle>> {
    friend class IspBase<Pipe1<Handle>>;
    static_assert(Handle != nullptr, "DCMIPP handle must not be null");
    static constexpr uint32_t Pipe = DCMIPP_PIPE0;
    using Caps = Stm32PipeCaps<Pipe>;

  public:
    static constexpr DCMIPP_HandleTypeDef *handle = Handle;
    static constexpr uint32_t pipeId = Pipe;

  private:
    bool configImpl(const IspTypes::Config &config)
    {
        config_ = config;
        RETURN_IF_FALSE(::Crop<Handle, Pipe>::disable());
        RETURN_IF_FALSE(::Crop<Handle, Pipe>::config(&config_.cs));
        return true;
    }

    bool enableImpl()
    {
        RETURN_IF_FALSE(::Crop<Handle, Pipe>::disable());
        return true;
    }

    bool disableImpl()
    {
        RETURN_IF_FALSE(::Crop<Handle, Pipe>::disable());
        return true;
    }

    IspTypes::Config config_{};
};
