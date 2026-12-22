#pragma once
#include "../../core/isp_base.hpp"
#include "../../macro.hpp"
#include "blc.hpp"
#include "bpc.hpp"
#include "caps.hpp"
#include "contrast.hpp"
#include "crop.hpp"
#include "dcmipp.h"
#include "demosaic.hpp"
#include "downsize.hpp"
#include "format.hpp"
#include "gamma.hpp"
#include "rgb2yuv.hpp"
#include "stm32n6xx_hal.h"
#include "stm32n6xx_hal_dcmipp.h"
#include "wb.hpp"

template <DCMIPP_HandleTypeDef *Handle>
class Pipe1 final : public IspBase<Pipe1<Handle>> {
    friend class IspBase<Pipe1<Handle>>;
    static_assert(Handle != nullptr, "DCMIPP handle must not be null");
    static constexpr uint32_t Pipe = DCMIPP_PIPE1;
    using Caps = Stm32PipeCaps<Pipe>;

  public:
    using Out = IspTypes::Out;
    static constexpr DCMIPP_HandleTypeDef *handle = Handle;
    static constexpr uint32_t pipeId = Pipe;

    /* Стадии обработки */
    auto bpc() requires(Caps::bpc) { return ::Bpc<Handle, Pipe>{}; }
    auto blc() requires(Caps::blc) { return ::Blc<Handle, Pipe>{}; }
    auto contrast() requires(Caps::contrast) { return ::Contrast<Handle, Pipe>{}; }
    auto wb() requires(Caps::wb) { return ::Wb<Handle, Pipe>{}; }
    auto demosaic() requires(Caps::demosaic) { return ::Demosaic<Handle, Pipe>{}; }

    /* Стадии постобработки */
    auto crop() requires(Caps::crop) { return ::Crop<Handle, Pipe>{}; }
    auto downsize() requires(Caps::downsize) { return ::Downsize<Handle, Pipe>{}; }
    auto format() requires(Caps::format) { return ::Format<Handle, Pipe>{}; }
    auto rgb2yuv() requires(Caps::rgb2yuv) { return ::Rgb2Yuv<Handle, Pipe>{}; }
    auto gamma() requires(Caps::gamma) { return ::Gamma<Handle, Pipe>{}; }

  private:
    bool configImpl(const IspTypes::Config &config)
    {
        config_ = config;
        RETURN_IF_FALSE(demosaic().config(config_.inp));
        RETURN_IF_FALSE(wb().config(&config_.wb, config_.exposure));
        RETURN_IF_FALSE(blc().config(&config_.blackLevel));
        RETURN_IF_FALSE(contrast().config(&config_.contrast));
        RETURN_IF_FALSE(bpc().config(config_.badPixel.strength));
        RETURN_IF_FALSE(format().config(config_.wOut, config_.fmt));
        RETURN_IF_FALSE(crop().config(&config_.cs));
        RETURN_IF_FALSE(downsize().config(&config_.ds));
        if (config_.fmt == IspTypes::Out::Yuv420)
            RETURN_IF_FALSE(rgb2yuv().config());
        return true;
    }

    bool enableImpl()
    {
        RETURN_IF_FALSE(demosaic().enable());
        RETURN_IF_FALSE(wb().enable());
        RETURN_IF_FALSE(blc().enable());
        RETURN_IF_FALSE(contrast().enable());
        RETURN_IF_FALSE(gamma().enable());
        if (config_.badPixel.enabled)
            RETURN_IF_FALSE(bpc().enable());
        else
            RETURN_IF_FALSE(bpc().disable());
        RETURN_IF_FALSE(crop().enable());
        RETURN_IF_FALSE(downsize().enable());
        if (config_.fmt == IspTypes::Out::Yuv420)
            RETURN_IF_FALSE(rgb2yuv().enable());
        else
            RETURN_IF_FALSE(rgb2yuv().disable());
        return true;
    }

    bool disableImpl()
    {
        RETURN_IF_FALSE(demosaic().disable());
        RETURN_IF_FALSE(wb().disable());
        RETURN_IF_FALSE(blc().disable());
        RETURN_IF_FALSE(contrast().disable());
        RETURN_IF_FALSE(gamma().disable());
        RETURN_IF_FALSE(bpc().disable());
        RETURN_IF_FALSE(crop().disable());
        RETURN_IF_FALSE(downsize().disable());
        RETURN_IF_FALSE(rgb2yuv().disable());
        return true;
    }

    IspTypes::Config config_{};
};
