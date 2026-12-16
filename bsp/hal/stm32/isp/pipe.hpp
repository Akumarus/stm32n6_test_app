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

#define ISP_CALL(cap, Stage, call) ISP_APPLY(Caps::cap, ::Stage<Handle, Pipe>::call)
#define ISP_CALL_OR(cap, Stage, fallback, call)                                                    \
    ISP_APPLY_OR(Caps::cap, fallback, ::Stage<Handle, Pipe>::call)

template <DCMIPP_HandleTypeDef *Handle, uint32_t Pipe>
class Stm32Pipe final : public IspBase<Stm32Pipe<Handle, Pipe>> {
    friend class IspBase<Stm32Pipe<Handle, Pipe>>;
    static_assert(Handle != nullptr, "DCMIPP handle must not be null");

    using Caps = Stm32PipeCaps<Pipe>;

  public:
    using Config = IspTypes::Config;
    using Inp = IspTypes::Inp;
    using Out = IspTypes::Out;
    using ShiftMult = IspTypes::ShiftMult;

    bool enablePipe2(uint32_t addr)
    {
        RETURN_IF_TRUE_CONSTEXPR(Pipe != DCMIPP_PIPE2);
        RETURN_IF_TRUE((addr & 0xF) != 0);
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_CSI_EnableShare(Handle, DCMIPP_PIPE2) == HAL_OK);
        RETURN_IF_FALSE(HAL_DCMIPP_CSI_PIPE_Start(Handle, DCMIPP_PIPE2, DCMIPP_VIRTUAL_CHANNEL1,
                                                  addr, DCMIPP_MODE_CONTINUOUS) == HAL_OK);
        return true;
    }

    bool disablePipe2()
    {
        RETURN_IF_TRUE_CONSTEXPR(Pipe != DCMIPP_PIPE2);
        RETURN_IF_FALSE(HAL_DCMIPP_CSI_PIPE_Stop(Handle, DCMIPP_PIPE2, DCMIPP_VIRTUAL_CHANNEL1) ==
                        HAL_OK);
        return true;
    }

  private:
    /* Коррекция битых пикселей */
    bool configBadPixelRemovalImpl(uint32_t strength) { ISP_CALL(bpc, Bpc, config(strength)); }
    bool enableBadPixelRemovalImpl() { ISP_CALL(bpc, Bpc, enable()); }
    bool disableBadPixelRemovalImpl() { ISP_CALL(bpc, Bpc, disable()); }
    bool readBadPixelCountImpl(uint32_t *count) { ISP_CALL(bpc, Bpc, readCount(count)); }
    bool setBadPixelAutoImpl(bool on) { ISP_CALL(bpc, Bpc, setAuto(on)); }
    bool badPixelAutoStepImpl(uint32_t gainMdb) { ISP_CALL(bpc, Bpc, autoStep(gainMdb)); }
    uint32_t badPixelStrengthImpl() { ISP_CALL_OR(bpc, Bpc, 0u, strength()); }
    bool badPixelAutoImpl() { ISP_CALL_OR(bpc, Bpc, false, autoEnabled()); }
    bool badPixelEnabledImpl() { ISP_CALL_OR(bpc, Bpc, false, isEnabled()); }

    /* Черный уровень */
    bool configBlackLevelImpl(Config *cfg) { ISP_CALL(blc, Blc, config(&cfg->blackLevel)); }
    bool enableBlackLevelImpl() { ISP_CALL(blc, Blc, enable()); }
    bool disableBlackLevelImpl() { ISP_CALL(blc, Blc, disable()); }

    /* Контраст */
    bool configContrastImpl(Config *cfg) { ISP_CALL(contrast, Contrast, config(&cfg->contrast)); }
    bool enableContrastImpl() { ISP_CALL(contrast, Contrast, enable()); }
    bool disableContrastImpl() { ISP_CALL(contrast, Contrast, disable()); }

    /* Баланс белого */
    bool configWhiteBalanceImpl(Config *cfg) { ISP_CALL(wb, Wb, config(&cfg->wb, cfg->exposure)); }
    bool enableWhiteBalanceImpl() { ISP_CALL(wb, Wb, enable()); }
    bool disableWhiteBalanceImpl() { ISP_CALL(wb, Wb, disable()); }

    /* Демозаика */
    bool configDemosaicingImpl(Config *cfg) { ISP_CALL(demosaic, Demosaic, config(cfg->inp)); }
    bool enableDemosaicingImpl() { ISP_CALL(demosaic, Demosaic, enable()); }
    bool disableDemosaicingImpl() { ISP_CALL(demosaic, Demosaic, disable()); }

    /* Формат кадра */
    bool configFormatImpl(Config *cfg) { ISP_CALL(format, Format, config(cfg->wOut, cfg->fmt)); }

    /* Кроп */
    bool configCropImpl(Config *cfg) { ISP_CALL(crop, Crop, config(&cfg->cs)); }
    bool enableCropImpl() { ISP_CALL(crop, Crop, enable()); }
    bool disableCropImpl() { ISP_CALL(crop, Crop, disable()); }

    /* Уменьшение размера */
    bool configDownsizeImpl(Config *cfg) { ISP_CALL(downsize, Downsize, config(&cfg->ds)); }
    bool enableDownsizeImpl() { ISP_CALL(downsize, Downsize, enable()); }
    bool disableDownsizeImpl() { ISP_CALL(downsize, Downsize, disable()); }

    /* Преобразование RGB -> YUV */
    bool configRgb2YuvImpl() { ISP_CALL(rgb2yuv, Rgb2Yuv, config()); }
    bool enableRgb2YuvImpl() { ISP_CALL(rgb2yuv, Rgb2Yuv, enable()); }
    bool disableRgb2YuvImpl() { ISP_CALL(rgb2yuv, Rgb2Yuv, disable()); }

    /* Гамма */
    bool enableGammaImpl() { ISP_CALL(gamma, Gamma, enable()); }
    bool disableGammaImpl() { ISP_CALL(gamma, Gamma, disable()); }
};

#undef ISP_CALL
#undef ISP_CALL_OR
