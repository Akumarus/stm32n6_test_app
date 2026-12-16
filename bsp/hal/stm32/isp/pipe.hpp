#pragma once
#include "../../core/isp_base.hpp"
#include "../../macro.hpp"
#include "caps.hpp"
#include "bpc.hpp"
#include "blc.hpp"
#include "contrast.hpp"
#include "crop.hpp"
#include "demosaic.hpp"
#include "downsize.hpp"
#include "format.hpp"
#include "gamma.hpp"
#include "rgb2yuv.hpp"
#include "wb.hpp"
#include "dcmipp.h"
#include "stm32n6xx_hal.h"
#include "stm32n6xx_hal_dcmipp.h"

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

    bool calibrateBlackLevel(uint32_t width, uint32_t height, uint8_t bits, uint8_t *red,
                             uint8_t *green, uint8_t *blue)
    {
        if constexpr (!Caps::blc)
            return false;

        RETURN_IF_NULL(red);
        RETURN_IF_NULL(green);
        RETURN_IF_NULL(blue);
        RETURN_IF_ZERO(width);
        RETURN_IF_ZERO(height);

        (void)bits;

        DCMIPP_StatisticExtractionConfTypeDef stat = {};
        stat.Mode = DCMIPP_STAT_EXT_MODE_AVERAGE;
        stat.Bins = DCMIPP_STAT_EXT_AVER_MODE_ALL_PIXELS;

        /* Чистый старт: выключаем статистику, если она осталась от прошлой попытки. */
        (void)HAL_DCMIPP_PIPE_DisableISPAreaStatisticExtraction(Handle, DCMIPP_PIPE1);
        for (uint8_t i = 0; i < 3; ++i)
            (void)HAL_DCMIPP_PIPE_DisableISPStatisticExtraction(Handle, DCMIPP_PIPE1, i + 1);

        const uint32_t sources[3] = {
            DCMIPP_STAT_EXT_SOURCE_PRE_BLKLVL_R,
            DCMIPP_STAT_EXT_SOURCE_PRE_BLKLVL_G,
            DCMIPP_STAT_EXT_SOURCE_PRE_BLKLVL_B,
        };

        for (uint8_t i = 0; i < 3; ++i) {
            stat.Source = sources[i];
            RETURN_IF_FALSE(HAL_DCMIPP_PIPE_SetISPStatisticExtractionConfig(Handle, DCMIPP_PIPE1,
                                                                            i + 1, &stat) ==
                            HAL_OK);
            RETURN_IF_FALSE(HAL_DCMIPP_PIPE_EnableISPStatisticExtraction(Handle, DCMIPP_PIPE1,
                                                                        i + 1) == HAL_OK);
        }

        DCMIPP_StatisticExtractionAreaConfTypeDef area = {};
        area.HStart = 0;
        area.VStart = 0;
        area.HSize = width;
        area.VSize = height;

        RETURN_IF_FALSE(
            HAL_DCMIPP_PIPE_SetISPAreaStatisticExtractionConfig(Handle, DCMIPP_PIPE1, &area) ==
            HAL_OK);
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_EnableISPAreaStatisticExtraction(Handle, DCMIPP_PIPE1) ==
                        HAL_OK);

        /* Счётчик кадров: ждём несколько полных кадров, чтобы статистика
           успела накопить данные именно по нашей области. */
        MODIFY_REG(Handle->Instance->CMCR, DCMIPP_CMCR_PSFC, DCMIPP_PIPE1 << DCMIPP_CMCR_PSFC_Pos);
        const uint32_t frameStart = Handle->Instance->CMFRCR;
        for (uint32_t i = 0; i < 100; ++i) {
            HAL_Delay(5);
            if ((Handle->Instance->CMFRCR - frameStart) >= 3)
                break;
        }
        if (Handle->Instance->CMFRCR == frameStart)
            return false;

        uint32_t accu[3] = {};
        for (uint8_t i = 0; i < 3; ++i) {
            RETURN_IF_FALSE(HAL_DCMIPP_PIPE_GetISPAccumulatedStatisticsCounter(
                                Handle, DCMIPP_PIPE1, i + 1, &accu[i]) == HAL_OK);
        }

        (void)HAL_DCMIPP_PIPE_DisableISPAreaStatisticExtraction(Handle, DCMIPP_PIPE1);
        for (uint8_t i = 0; i < 3; ++i)
            (void)HAL_DCMIPP_PIPE_DisableISPStatisticExtraction(Handle, DCMIPP_PIPE1, i + 1);

        /* ACU = сумма / 256. Для RGGB-подобной мозаики:
           R = N/4, G = N/2, B = N/4 пикселей.
           Статистика DCMIPP 8-битная (бины 4..251), поэтому BLC = avg напрямую. */
        const uint64_t pixels = uint64_t(width) * height;
        const uint64_t counts[3] = {pixels / 4u, pixels / 2u, pixels / 4u};
        uint32_t avg[3] = {};

        for (uint8_t i = 0; i < 3; ++i) {
            RETURN_IF_ZERO(counts[i]);
            avg[i] = uint32_t((uint64_t(accu[i]) * 256u + counts[i] / 2u) / counts[i]);
        }

        /* Если даже зелёный канал в среднем слишком светлый, это не тёмная
           сцена — калибровать по ней нельзя. */
        if (avg[1] > 64u)
            return false;

        uint8_t blc[3];
        for (uint8_t i = 0; i < 3; ++i) {
            const uint32_t value = avg[i];
            blc[i] = uint8_t(value > 255u ? 255u : value);
        }

        Config config = {};
        config.blackLevel = IspTypes::BlackLevel::make(blc[0], blc[1], blc[2]);

        RETURN_IF_FALSE(configBlackLevelImpl(&config));
        RETURN_IF_FALSE(enableBlackLevelImpl());

        *red = blc[0];
        *green = blc[1];
        *blue = blc[2];
        return true;
    }

    bool enableShare()
    {
        if constexpr (Pipe != DCMIPP_PIPE2)
            return false;

        static bool shareEnabled = false;
        if (shareEnabled)
            return true;

        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_CSI_EnableShare(Handle, DCMIPP_PIPE2) == HAL_OK);
        shareEnabled = true;
        return true;
    }

    bool enablePipe2(uint32_t addr)
    {
        if constexpr (Pipe != DCMIPP_PIPE2)
            return false;

        if ((addr & 0xFu) != 0)
            return false;

        return HAL_DCMIPP_CSI_PIPE_Start(Handle, DCMIPP_PIPE2, DCMIPP_VIRTUAL_CHANNEL1, addr,
                                         DCMIPP_MODE_CONTINUOUS) == HAL_OK;
    }

    bool disablePipe2()
    {
        if constexpr (Pipe != DCMIPP_PIPE2)
            return false;

        return HAL_DCMIPP_CSI_PIPE_Stop(Handle, DCMIPP_PIPE2, DCMIPP_VIRTUAL_CHANNEL1) == HAL_OK;
    }

  private:
    bool configBadPixelRemovalImpl(uint32_t strength)
    {
        ISP_APPLY(Caps::bpc, ::Bpc<Handle, Pipe>::config(strength));
    }

    bool enableBadPixelRemovalImpl()
    {
        ISP_APPLY(Caps::bpc, ::Bpc<Handle, Pipe>::enable());
    }

    bool disableBadPixelRemovalImpl()
    {
        ISP_APPLY(Caps::bpc, ::Bpc<Handle, Pipe>::disable());
    }

    bool readBadPixelCountImpl(uint32_t *count)
    {
        ISP_APPLY(Caps::bpc, ::Bpc<Handle, Pipe>::readCount(count));
    }

    bool setBadPixelAutoImpl(bool on)
    {
        ISP_APPLY(Caps::bpc, ::Bpc<Handle, Pipe>::setAuto(on));
    }

    bool badPixelAutoStepImpl(uint32_t gainMdb)
    {
        ISP_APPLY(Caps::bpc, ::Bpc<Handle, Pipe>::autoStep(gainMdb));
    }

    uint32_t badPixelStrengthImpl()
    {
        ISP_APPLY_OR(Caps::bpc, 0u, ::Bpc<Handle, Pipe>::strength());
    }

    bool badPixelAutoImpl()
    {
        ISP_APPLY_OR(Caps::bpc, false, ::Bpc<Handle, Pipe>::autoEnabled());
    }

    bool badPixelEnabledImpl()
    {
        ISP_APPLY_OR(Caps::bpc, false, ::Bpc<Handle, Pipe>::isEnabled());
    }

    bool configBlackLevelImpl(Config *config)
    {
        RETURN_IF_NULL(config);
        ISP_APPLY(Caps::blc, ::Blc<Handle, Pipe>::config(&config->blackLevel));
    }

    bool enableBlackLevelImpl()
    {
        ISP_APPLY(Caps::blc, ::Blc<Handle, Pipe>::enable());
    }

    bool disableBlackLevelImpl()
    {
        ISP_APPLY(Caps::blc, ::Blc<Handle, Pipe>::disable());
    }

    bool configContrastImpl(Config *config)
    {
        RETURN_IF_NULL(config);
        ISP_APPLY(Caps::contrast, ::Contrast<Handle, Pipe>::config(&config->contrast));
    }

    bool enableContrastImpl()
    {
        ISP_APPLY(Caps::contrast, ::Contrast<Handle, Pipe>::enable());
    }

    bool disableContrastImpl()
    {
        ISP_APPLY(Caps::contrast, ::Contrast<Handle, Pipe>::disable());
    }

    bool configWhiteBalanceImpl(Config *config)
    {
        RETURN_IF_NULL(config);
        ISP_APPLY(Caps::wb, ::Wb<Handle, Pipe>::config(&config->wb, config->exposure));
    }

    bool enableWhiteBalanceImpl()
    {
        ISP_APPLY(Caps::wb, ::Wb<Handle, Pipe>::enable());
    }

    bool disableWhiteBalanceImpl()
    {
        ISP_APPLY(Caps::wb, ::Wb<Handle, Pipe>::disable());
    }

    bool configDemosaicingImpl(Config *config)
    {
        RETURN_IF_NULL(config);
        ISP_APPLY(Caps::demosaic, ::Demosaic<Handle, Pipe>::config(config->inp));
    }

    bool enableDemosaicingImpl()
    {
        ISP_APPLY(Caps::demosaic, ::Demosaic<Handle, Pipe>::enable());
    }

    bool disableDemosaicingImpl()
    {
        ISP_APPLY(Caps::demosaic, ::Demosaic<Handle, Pipe>::disable());
    }

    bool configFormatImpl(Config *config)
    {
        RETURN_IF_NULL(config);
        ISP_APPLY(Caps::format, ::Format<Handle, Pipe>::config(config->wOut, config->fmt));
    }

    bool configCropImpl(Config *config)
    {
        RETURN_IF_NULL(config);
        ISP_APPLY(Caps::crop, ::Crop<Handle, Pipe>::config(&config->cs));
    }

    bool enableCropImpl()
    {
        ISP_APPLY(Caps::crop, ::Crop<Handle, Pipe>::enable());
    }

    bool disableCropImpl()
    {
        ISP_APPLY(Caps::crop, ::Crop<Handle, Pipe>::disable());
    }

    bool configDownsizeImpl(Config *config)
    {
        RETURN_IF_NULL(config);
        ISP_APPLY(Caps::downsize, ::Downsize<Handle, Pipe>::config(&config->ds));
    }

    bool enableDownsizeImpl()
    {
        ISP_APPLY(Caps::downsize, ::Downsize<Handle, Pipe>::enable());
    }

    bool disableDownsizeImpl()
    {
        ISP_APPLY(Caps::downsize, ::Downsize<Handle, Pipe>::disable());
    }

    bool configRgb2YuvImpl()
    {
        ISP_APPLY(Caps::rgb2yuv, ::Rgb2Yuv<Handle, Pipe>::config());
    }

    bool enableRgb2YuvImpl()
    {
        ISP_APPLY(Caps::rgb2yuv, ::Rgb2Yuv<Handle, Pipe>::enable());
    }

    bool disableRgb2YuvImpl()
    {
        ISP_APPLY(Caps::rgb2yuv, ::Rgb2Yuv<Handle, Pipe>::disable());
    }

    bool enableGammaImpl()
    {
        ISP_APPLY(Caps::gamma, ::Gamma<Handle, Pipe>::enable());
    }

    bool disableGammaImpl()
    {
        ISP_APPLY(Caps::gamma, ::Gamma<Handle, Pipe>::disable());
    }
};
