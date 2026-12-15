#pragma once
#include "../macro.hpp"
#include "dcmipp.h"
#include "isp_base.hpp"
#include "stm32n6xx_hal.h"
#include "stm32n6xx_hal_dcmipp.h"
#include <cmath>

template <DCMIPP_HandleTypeDef *Handle, uint32_t Pipe>
class Isp final : public IspBase<Isp<Handle, Pipe>> {
    friend class IspBase<Isp<Handle, Pipe>>;
    static_assert(Handle != nullptr, "DCMIPP handle must not be null");

  public:
    using Config = typename IspBase<Isp<Handle, Pipe>>::Config;
    using Inp = typename IspBase<Isp<Handle, Pipe>>::Inp;
    using Out = typename IspBase<Isp<Handle, Pipe>>::Out;
    using ShiftMult = typename IspBase<Isp<Handle, Pipe>>::ShiftMult;

    bool calibrateBlackLevel(uint32_t width, uint32_t height, uint8_t bits, uint8_t *red,
                                  uint8_t *green, uint8_t *blue)
    {
        if (red == nullptr || green == nullptr || blue == nullptr || width == 0 || height == 0)
            return false;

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
                                                                            i + 1, &stat) == HAL_OK);
            RETURN_IF_FALSE(
                HAL_DCMIPP_PIPE_EnableISPStatisticExtraction(Handle, DCMIPP_PIPE1, i + 1) == HAL_OK);
        }

        DCMIPP_StatisticExtractionAreaConfTypeDef area = {};
        area.HStart = 0;
        area.VStart = 0;
        area.HSize = width;
        area.VSize = height;

        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_SetISPAreaStatisticExtractionConfig(Handle, DCMIPP_PIPE1,
                                                                            &area) == HAL_OK);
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
            if (counts[i] == 0)
                return false;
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
        config.blackLevel.red = blc[0];
        config.blackLevel.green = blc[1];
        config.blackLevel.blue = blc[2];

        RETURN_IF_FALSE(configBlackLevelImpl(&config));
        RETURN_IF_FALSE(enableBlackLevelImpl());

        *red = blc[0];
        *green = blc[1];
        *blue = blc[2];
        return true;
    }

    bool enableShare()
    {
        if (Pipe != DCMIPP_PIPE2)
            return false;

        static bool shareEnabled = false;
        if (shareEnabled)
            return true;

        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_CSI_EnableShare(Handle, Pipe) == HAL_OK);
        shareEnabled = true;
        return true;
    }

    bool enablePipe2(uint32_t addr)
    {
        if (Pipe != DCMIPP_PIPE2 || (addr & 0xFu) != 0)
            return false;

        return HAL_DCMIPP_CSI_PIPE_Start(Handle, Pipe, DCMIPP_VIRTUAL_CHANNEL1, addr,
                                         DCMIPP_MODE_CONTINUOUS) == HAL_OK;
    }

    bool disablePipe2()
    {
        if (Pipe != DCMIPP_PIPE2)
            return false;
        return HAL_DCMIPP_CSI_PIPE_Stop(Handle, Pipe, DCMIPP_VIRTUAL_CHANNEL1) == HAL_OK;
    }

  private:
    bool configDemosaicingImpl(Config *config)
    {
        DCMIPP_RawBayer2RGBConfTypeDef bayer{};
        bayer.RawBayerType = toHalRgb(config->inp);
        bayer.VLineStrength = DCMIPP_RAWBAYER_ALGO_STRENGTH_8;
        bayer.HLineStrength = DCMIPP_RAWBAYER_ALGO_STRENGTH_8;
        bayer.PeakStrength = DCMIPP_RAWBAYER_ALGO_STRENGTH_4;
        bayer.EdgeStrength = DCMIPP_RAWBAYER_ALGO_STRENGTH_16;
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_SetISPRawBayer2RGBConfig(Handle, DCMIPP_PIPE1, &bayer) ==
                        HAL_OK);
        return true;
    }

    bool enableDemosaicingImpl()
    {
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_EnableISPRawBayer2RGB(Handle, DCMIPP_PIPE1) == HAL_OK);
        return true;
    }

    bool disableDemosaicingImpl()
    {
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_DisableISPRawBayer2RGB(Handle, DCMIPP_PIPE1) == HAL_OK);
        return true;
    }

    bool configRgb2YuvImpl()
    {
    const auto n10 = [](uint32_t val) { return ((val) ^ 0x7FF) + 1; };
        DCMIPP_ColorConversionConfTypeDef yuv = {};
        yuv.ClampOutputSamples = ENABLE;
        yuv.OutputSamplesType = DCMIPP_CLAMP_YUV;
        yuv.RR = n10(26);
        yuv.RG = n10(87);
        yuv.RB = 112;
        yuv.RA = 128;
        yuv.GR = 47;
        yuv.GG = 157;
        yuv.GB = 16;
        yuv.GA = 16;
        yuv.BR = 112;
        yuv.BG = n10(102);
        yuv.BB = n10(10);
        yuv.BA = 128;

        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_SetYUVConversionConfig(Handle, DCMIPP_PIPE1, &yuv) == HAL_OK);
        return true;
    }

    bool enableRgb2YuvImpl()
    {
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_EnableYUVConversion(Handle, DCMIPP_PIPE1) == HAL_OK);
        return true;
    }

    bool disableRgb2YuvImpl()
    {
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_DisableYUVConversion(Handle, DCMIPP_PIPE1) == HAL_OK);
        return true;
    }

    bool configWhiteBalanceImpl(Config *config)
    {
        if (config == nullptr)
            return false;

        DCMIPP_ExposureConfTypeDef wb{};

        const uint32_t exposure = config->exposure ? config->exposure : 1000u;
        const auto combine = [exposure](uint32_t wbMilli) -> uint32_t {
            const uint64_t value = (uint64_t(wbMilli) * exposure + 500u) / 1000u;
            return uint32_t(value > 32000u ? 32000u : value);
        };

        const auto [shiftRed, multRed] = gain2ShiftMult(combine(config->wb.red));
        const auto [shiftGreen, multGreen] = gain2ShiftMult(combine(config->wb.green));
        const auto [shiftBlue, multBlue] = gain2ShiftMult(combine(config->wb.blue));

        wb.ShiftRed = shiftRed;
        wb.MultiplierRed = multRed;
        wb.ShiftGreen = shiftGreen;
        wb.MultiplierGreen = multGreen;
        wb.ShiftBlue = shiftBlue;
        wb.MultiplierBlue = multBlue;

        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_SetISPExposureConfig(Handle, DCMIPP_PIPE1, &wb) == HAL_OK);
        return true;
    }

    bool enableWhiteBalanceImpl()
    {
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_EnableISPExposure(Handle, DCMIPP_PIPE1) == HAL_OK);
        return true;
    }

    bool disableWhiteBalanceImpl()
    {
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_DisableISPExposure(Handle, DCMIPP_PIPE1) == HAL_OK);
        return true;
    }

    bool configBlackLevelImpl(Config *config)
    {
        DCMIPP_BlackLevelConfTypeDef blc{};
        blc.RedCompBlackLevel = config->blackLevel.red;
        blc.GreenCompBlackLevel = config->blackLevel.green;
        blc.BlueCompBlackLevel = config->blackLevel.blue;

        RETURN_IF_FALSE(
            HAL_DCMIPP_PIPE_SetISPBlackLevelCalibrationConfig(Handle, DCMIPP_PIPE1, &blc) == HAL_OK);
        return true;
    }

    bool enableBlackLevelImpl()
    {
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_EnableISPBlackLevelCalibration(Handle, DCMIPP_PIPE1) ==
                        HAL_OK);
        return true;
    }

    bool disableBlackLevelImpl()
    {
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_DisableISPBlackLevelCalibration(Handle, DCMIPP_PIPE1) ==
                        HAL_OK);
        return true;
    }

    bool configContrastImpl(Config *config)
    {
        if (config == nullptr || Pipe != DCMIPP_PIPE1)
            return false;

        /* DCMIPP хранит LUMx в 6 битах (0..63); в комментариях HAL ошибочно
           указано 0..31. Значения вне диапазона безопасно прижимаем. */
        const auto lum = [](uint8_t value) -> uint8_t { return value > 0x3Fu ? 0x3Fu : value; };

        DCMIPP_ContrastConfTypeDef contrast{};
        contrast.LUM_0 = lum(config->contrast.lum[0]);
        contrast.LUM_32 = lum(config->contrast.lum[1]);
        contrast.LUM_64 = lum(config->contrast.lum[2]);
        contrast.LUM_96 = lum(config->contrast.lum[3]);
        contrast.LUM_128 = lum(config->contrast.lum[4]);
        contrast.LUM_160 = lum(config->contrast.lum[5]);
        contrast.LUM_192 = lum(config->contrast.lum[6]);
        contrast.LUM_224 = lum(config->contrast.lum[7]);
        contrast.LUM_256 = lum(config->contrast.lum[8]);

        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_SetISPCtrlContrastConfig(Handle, DCMIPP_PIPE1, &contrast) ==
                        HAL_OK);
        return true;
    }

    bool enableContrastImpl()
    {
        if (Pipe != DCMIPP_PIPE1)
            return false;

        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_EnableISPCtrlContrast(Handle, DCMIPP_PIPE1) == HAL_OK);
        return true;
    }

    bool disableContrastImpl()
    {
        if (Pipe != DCMIPP_PIPE1)
            return false;

        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_DisableISPCtrlContrast(Handle, DCMIPP_PIPE1) == HAL_OK);
        return true;
    }

    bool enableGammaImpl()
    {
        if (Pipe != DCMIPP_PIPE1 && Pipe != DCMIPP_PIPE2)
            return false;

        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_EnableGammaConversion(Handle, Pipe) == HAL_OK);
        return true;
    }

    bool disableGammaImpl()
    {
        if (Pipe != DCMIPP_PIPE1 && Pipe != DCMIPP_PIPE2)
            return false;

        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_DisableGammaConversion(Handle, Pipe) == HAL_OK);
        return true;
    }

    bool configBadPixelRemovalImpl(uint32_t strength)
    {
        if (strength > 7u)
            strength = 7u;

        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_SetISPBadPixelRemovalConfig(Handle, DCMIPP_PIPE1, strength) ==
                        HAL_OK);
        badPixelStrength_ = strength;
        return true;
    }

    bool enableBadPixelRemovalImpl()
    {
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_EnableISPBadPixelRemoval(Handle, DCMIPP_PIPE1) == HAL_OK);
        badPixelEnabled_ = true;
        return true;
    }

    bool disableBadPixelRemovalImpl()
    {
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_DisableISPBadPixelRemoval(Handle, DCMIPP_PIPE1) == HAL_OK);
        badPixelEnabled_ = false;
        return true;
    }

    bool readBadPixelCountImpl(uint32_t *count)
    {
        if (count == nullptr)
            return false;

        if (HAL_DCMIPP_PIPE_GetISPRemovedBadPixelCounter(Handle, DCMIPP_PIPE1, count) == HAL_OK)
            return true;

        /* Если HAL не читает из-за состояния, берём регистр напрямую. */
        *count = Handle->Instance->P1BPRSR & DCMIPP_P1BPRSR_BADCNT;
        return true;
    }

    bool setBadPixelAutoImpl(bool on)
    {
        badPixelAuto_ = on;
        badPixelLpf_ = 0;

        if (on)
            return configBadPixelRemovalImpl(0);

        return true;
    }

    bool badPixelAutoStepImpl(uint32_t gainMdb)
    {
        if (!badPixelAuto_ || !badPixelEnabled_)
            return false;

        uint32_t bad = 0;
        if (!readBadPixelCountImpl(&bad))
            return false;

        if (badPixelLpf_ == 0)
            badPixelLpf_ = bad;
        else
            badPixelLpf_ = (badPixelLpf_ * 3u + bad) / 4u;

        /* Нет ни одного исправленного пикселя — нет причин усиливать фильтр.
           Иначе на чистой матрице STRENGTH уходит в максимум и начинает
           «исправлять» тонкие светлые линии и края объектов. */
        if (badPixelLpf_ == 0)
            return false;

        uint32_t gainCode = gainMdb / 300u;
        if (gainCode > 100u)
            gainCode = 100u;

        /* Чем выше gain, тем больше шумных «плохих» пикселей допустимо. */
        const uint32_t maxBad = 100u + gainCode * 4u;
        const uint32_t minBad = 30u + gainCode;
        const uint32_t maxStrength = 3u + gainCode / 50u; /* 3..5, не 7 */

        uint32_t strength = badPixelStrength_;
        if (badPixelLpf_ > maxBad && strength > 0u)
            --strength;
        else if (badPixelLpf_ < minBad && strength < maxStrength)
            ++strength;

        if (strength == badPixelStrength_)
            return false;

        return configBadPixelRemovalImpl(strength);
    }

    bool configCropImpl(Config *config)
    {
        if (config == nullptr || config->cs.hSize == 0 || config->cs.vSize == 0)
            return false;

        DCMIPP_CropConfTypeDef crop = {};
        crop.HStart = config->cs.hStart;
        crop.VStart = config->cs.vStart;
        crop.HSize = config->cs.hSize;
        crop.VSize = config->cs.vSize;
        crop.PipeArea = DCMIPP_POSITIVE_AREA;
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_SetCropConfig(Handle, Pipe, &crop) == HAL_OK);
        return true;
    }

    bool enableCropImpl()
    {
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_EnableCrop(Handle, Pipe) == HAL_OK);
        return true;
    }

    bool disableCropImpl()
    {
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_DisableCrop(Handle, Pipe) == HAL_OK);
        return true;
    }

    bool configDownsizeImpl(Config *config)
    {
        if (config == nullptr || config->ds.hOut == 0 || config->ds.vOut == 0 || config->ds.hInp == 0 ||
            config->ds.vInp == 0)
            return false;

        DCMIPP_DownsizeTypeDef ds = {};
        ds.HRatio = (uint32_t)(((float)config->ds.hInp / (float)config->ds.hOut) * 8192.F);
        ds.VRatio = (uint32_t)(((float)config->ds.vInp / (float)config->ds.vOut) * 8192.F);
        ds.HSize = config->ds.hOut;
        ds.VSize = config->ds.vOut;
        ds.HDivFactor = (uint32_t)std::floor((1024.F * 8192.F - 1.F) / (float)ds.HRatio);
        ds.VDivFactor = (uint32_t)std::floor((1024.F * 8192.F - 1.F) / (float)ds.VRatio);
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_SetDownsizeConfig(Handle, Pipe, &ds) == HAL_OK);
        return true;
    }

    bool enableDownsizeImpl()
    {
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_EnableDownsize(Handle, Pipe) == HAL_OK);
        return true;
    }

    bool disableDownsizeImpl()
    {
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_DisableDownsize(Handle, Pipe) == HAL_OK);
        return true;
    }

    bool configFormatImpl(Config *config)
    {
        if (config == nullptr || config->wOut == 0)
            return false;
        if (config->fmt != Out::Rgb565 && config->fmt != Out::Yuv420)
            return false;

        DCMIPP_PipeConfTypeDef pc = {};
        pc.FrameRate = DCMIPP_FRAME_RATE_ALL;
        pc.PixelPipePitch = (config->fmt == Out::Rgb565) ? config->wOut * 2u : config->wOut;
        pc.PixelPackerFormat = toHalFmt(config->fmt);
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_SetConfig(Handle, Pipe, &pc) == HAL_OK);
        return true;
    }

    static uint32_t toHalRgb(Inp inp)
    {
        switch (inp) {
            case Inp::Rggb: return DCMIPP_RAWBAYER_RGGB;
            case Inp::Grbg: return DCMIPP_RAWBAYER_GRBG;
            case Inp::Gbrg: return DCMIPP_RAWBAYER_GBRG;
            case Inp::Bggr: return DCMIPP_RAWBAYER_BGGR;
        }
        return DCMIPP_RAWBAYER_RGGB;
    }

    static uint32_t toHalFmt(Out fmt)
    {
        switch (fmt) {
            case Out::Rgb565: return DCMIPP_PIXEL_PACKER_FORMAT_RGB565_1;
            case Out::Yuv420: return DCMIPP_PIXEL_PACKER_FORMAT_YUV420_3;
            default: return DCMIPP_PIXEL_PACKER_FORMAT_RGB565_1;
        }
        return DCMIPP_PIXEL_PACKER_FORMAT_RGB565_1;
    }

    static ShiftMult gain2ShiftMult(uint32_t milli)
    {
        if (milli < 100u) {
            milli = 100u;
        }

        if (milli > 32000u) {
            milli = 32000u;
        }

        uint32_t v = (milli * 128u + 500u) / 1000u;
        uint8_t shift = 0;
        while (v > 255u) {
            v = (v + 1u) / 2u;
            shift++;
        }
        return {shift, static_cast<uint8_t>(v)};
    }

    uint32_t badPixelStrengthImpl() { return badPixelStrength_; }
    bool badPixelAutoImpl() { return badPixelAuto_; }
    bool badPixelEnabledImpl() { return badPixelEnabled_; }

    uint32_t badPixelStrength_ = 0;
    uint32_t badPixelLpf_ = 0;
    bool badPixelAuto_ = false;
    bool badPixelEnabled_ = false;
};

using IspPipe1 = Isp<&hdcmipp, DCMIPP_PIPE1>;
using IspPipe2 = Isp<&hdcmipp, DCMIPP_PIPE2>;
