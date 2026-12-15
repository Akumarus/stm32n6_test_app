#include "isp.hpp"
#include "../macro.hpp"
#include "stm32n6xx_hal.h"
#include "stm32n6xx_hal_dcmipp.h"
#include <cmath>

bool Isp::configDemosaicingImpl(Config *config)
{
    DCMIPP_RawBayer2RGBConfTypeDef bayer{};
    bayer.RawBayerType = toHalRgb(config->inp);
    bayer.VLineStrength = DCMIPP_RAWBAYER_ALGO_STRENGTH_8;
    bayer.HLineStrength = DCMIPP_RAWBAYER_ALGO_STRENGTH_8;
    bayer.PeakStrength = DCMIPP_RAWBAYER_ALGO_STRENGTH_4;
    bayer.EdgeStrength = DCMIPP_RAWBAYER_ALGO_STRENGTH_16;
    RETURN_IF_FALSE(HAL_DCMIPP_PIPE_SetISPRawBayer2RGBConfig(&hdcmipp, DCMIPP_PIPE1, &bayer) ==
                    HAL_OK);
    return true;
}

bool Isp::enableDemosaicingImpl()
{
    RETURN_IF_FALSE(HAL_DCMIPP_PIPE_EnableISPRawBayer2RGB(&hdcmipp, DCMIPP_PIPE1) == HAL_OK);
    return true;
}

bool Isp::disableDemosaicingImpl()
{
    RETURN_IF_FALSE(HAL_DCMIPP_PIPE_DisableISPRawBayer2RGB(&hdcmipp, DCMIPP_PIPE1) == HAL_OK);
    return true;
}

bool Isp::configRgb2YuvImpl()
{
#define N10(val) (((val) ^ 0x7FF) + 1)
    DCMIPP_ColorConversionConfTypeDef yuv = {};
    yuv.ClampOutputSamples = ENABLE;
    yuv.OutputSamplesType = DCMIPP_CLAMP_YUV;
    yuv.RR = N10(26);
    yuv.RG = N10(87);
    yuv.RB = 112;
    yuv.RA = 128;
    yuv.GR = 47;
    yuv.GG = 157;
    yuv.GB = 16;
    yuv.GA = 16;
    yuv.BR = 112;
    yuv.BG = N10(102);
    yuv.BB = N10(10);
    yuv.BA = 128;

    RETURN_IF_FALSE(HAL_DCMIPP_PIPE_SetYUVConversionConfig(&hdcmipp, DCMIPP_PIPE1, &yuv) == HAL_OK);
    return true;
}

bool Isp::enableRgb2YuvImpl()
{
    RETURN_IF_FALSE(HAL_DCMIPP_PIPE_EnableYUVConversion(&hdcmipp, DCMIPP_PIPE1) == HAL_OK);
    return true;
}

bool Isp::disableRgb2YuvImpl()
{
    RETURN_IF_FALSE(HAL_DCMIPP_PIPE_DisableYUVConversion(&hdcmipp, DCMIPP_PIPE1) == HAL_OK);
    return true;
}

bool Isp::configWhiteBalanceImpl(Config *config)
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

    RETURN_IF_FALSE(HAL_DCMIPP_PIPE_SetISPExposureConfig(&hdcmipp, DCMIPP_PIPE1, &wb) == HAL_OK);
    return true;
}

bool Isp::enableWhiteBalanceImpl()
{
    RETURN_IF_FALSE(HAL_DCMIPP_PIPE_EnableISPExposure(&hdcmipp, DCMIPP_PIPE1) == HAL_OK);
    return true;
}

bool Isp::disableWhiteBalanceImpl()
{
    RETURN_IF_FALSE(HAL_DCMIPP_PIPE_DisableISPExposure(&hdcmipp, DCMIPP_PIPE1) == HAL_OK);
    return true;
}

bool Isp::configBlackLevelImpl(Config *config)
{
    DCMIPP_BlackLevelConfTypeDef blc{};
    blc.RedCompBlackLevel = config->blackLevel.red;
    blc.GreenCompBlackLevel = config->blackLevel.green;
    blc.BlueCompBlackLevel = config->blackLevel.blue;

    RETURN_IF_FALSE(
        HAL_DCMIPP_PIPE_SetISPBlackLevelCalibrationConfig(&hdcmipp, DCMIPP_PIPE1, &blc) == HAL_OK);
    return true;
}

bool Isp::enableBlackLevelImpl()
{
    RETURN_IF_FALSE(HAL_DCMIPP_PIPE_EnableISPBlackLevelCalibration(&hdcmipp, DCMIPP_PIPE1) ==
                    HAL_OK);
    return true;
}

bool Isp::disableBlackLevelImpl()
{
    RETURN_IF_FALSE(HAL_DCMIPP_PIPE_DisableISPBlackLevelCalibration(&hdcmipp, DCMIPP_PIPE1) ==
                    HAL_OK);
    return true;
}

bool Isp::configContrastImpl(Config *config)
{
    if (config == nullptr || pipe != DCMIPP_PIPE1)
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

    RETURN_IF_FALSE(HAL_DCMIPP_PIPE_SetISPCtrlContrastConfig(&hdcmipp, DCMIPP_PIPE1, &contrast) ==
                    HAL_OK);
    return true;
}

bool Isp::enableContrastImpl()
{
    if (pipe != DCMIPP_PIPE1)
        return false;

    RETURN_IF_FALSE(HAL_DCMIPP_PIPE_EnableISPCtrlContrast(&hdcmipp, DCMIPP_PIPE1) == HAL_OK);
    return true;
}

bool Isp::disableContrastImpl()
{
    if (pipe != DCMIPP_PIPE1)
        return false;

    RETURN_IF_FALSE(HAL_DCMIPP_PIPE_DisableISPCtrlContrast(&hdcmipp, DCMIPP_PIPE1) == HAL_OK);
    return true;
}

bool Isp::enableGammaImpl()
{
    if (pipe != DCMIPP_PIPE1 && pipe != DCMIPP_PIPE2)
        return false;

    RETURN_IF_FALSE(HAL_DCMIPP_PIPE_EnableGammaConversion(&hdcmipp, pipe) == HAL_OK);
    return true;
}

bool Isp::disableGammaImpl()
{
    if (pipe != DCMIPP_PIPE1 && pipe != DCMIPP_PIPE2)
        return false;

    RETURN_IF_FALSE(HAL_DCMIPP_PIPE_DisableGammaConversion(&hdcmipp, pipe) == HAL_OK);
    return true;
}

bool Isp::calibrateBlackLevel(uint32_t width, uint32_t height, uint8_t bits, uint8_t *red,
                              uint8_t *green, uint8_t *blue)
{
    if (red == nullptr || green == nullptr || blue == nullptr || width == 0 || height == 0)
        return false;

    (void)bits;

    DCMIPP_StatisticExtractionConfTypeDef stat = {};
    stat.Mode = DCMIPP_STAT_EXT_MODE_AVERAGE;
    stat.Bins = DCMIPP_STAT_EXT_AVER_MODE_ALL_PIXELS;

    /* Чистый старт: выключаем статистику, если она осталась от прошлой попытки. */
    (void)HAL_DCMIPP_PIPE_DisableISPAreaStatisticExtraction(&hdcmipp, DCMIPP_PIPE1);
    for (uint8_t i = 0; i < 3; ++i)
        (void)HAL_DCMIPP_PIPE_DisableISPStatisticExtraction(&hdcmipp, DCMIPP_PIPE1, i + 1);

    const uint32_t sources[3] = {
        DCMIPP_STAT_EXT_SOURCE_PRE_BLKLVL_R,
        DCMIPP_STAT_EXT_SOURCE_PRE_BLKLVL_G,
        DCMIPP_STAT_EXT_SOURCE_PRE_BLKLVL_B,
    };

    for (uint8_t i = 0; i < 3; ++i) {
        stat.Source = sources[i];
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_SetISPStatisticExtractionConfig(&hdcmipp, DCMIPP_PIPE1,
                                                                        i + 1, &stat) == HAL_OK);
        RETURN_IF_FALSE(
            HAL_DCMIPP_PIPE_EnableISPStatisticExtraction(&hdcmipp, DCMIPP_PIPE1, i + 1) == HAL_OK);
    }

    DCMIPP_StatisticExtractionAreaConfTypeDef area = {};
    area.HStart = 0;
    area.VStart = 0;
    area.HSize = width;
    area.VSize = height;

    RETURN_IF_FALSE(HAL_DCMIPP_PIPE_SetISPAreaStatisticExtractionConfig(&hdcmipp, DCMIPP_PIPE1,
                                                                        &area) == HAL_OK);
    RETURN_IF_FALSE(HAL_DCMIPP_PIPE_EnableISPAreaStatisticExtraction(&hdcmipp, DCMIPP_PIPE1) ==
                    HAL_OK);

    /* Счётчик кадров: ждём несколько полных кадров, чтобы статистика
       успела накопить данные именно по нашей области. */
    MODIFY_REG(hdcmipp.Instance->CMCR, DCMIPP_CMCR_PSFC, DCMIPP_PIPE1 << DCMIPP_CMCR_PSFC_Pos);
    const uint32_t frameStart = hdcmipp.Instance->CMFRCR;
    for (uint32_t i = 0; i < 100; ++i) {
        HAL_Delay(5);
        if ((hdcmipp.Instance->CMFRCR - frameStart) >= 3)
            break;
    }
    if (hdcmipp.Instance->CMFRCR == frameStart)
        return false;

    uint32_t accu[3] = {};
    for (uint8_t i = 0; i < 3; ++i) {
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_GetISPAccumulatedStatisticsCounter(
                            &hdcmipp, DCMIPP_PIPE1, i + 1, &accu[i]) == HAL_OK);
    }

    (void)HAL_DCMIPP_PIPE_DisableISPAreaStatisticExtraction(&hdcmipp, DCMIPP_PIPE1);
    for (uint8_t i = 0; i < 3; ++i)
        (void)HAL_DCMIPP_PIPE_DisableISPStatisticExtraction(&hdcmipp, DCMIPP_PIPE1, i + 1);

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

bool Isp::configBadPixelRemovalImpl(uint32_t strength)
{
    if (strength > 7u)
        strength = 7u;

    RETURN_IF_FALSE(HAL_DCMIPP_PIPE_SetISPBadPixelRemovalConfig(&hdcmipp, DCMIPP_PIPE1, strength) ==
                    HAL_OK);
    badPixelStrength_ = strength;
    return true;
}

bool Isp::enableBadPixelRemovalImpl()
{
    RETURN_IF_FALSE(HAL_DCMIPP_PIPE_EnableISPBadPixelRemoval(&hdcmipp, DCMIPP_PIPE1) == HAL_OK);
    badPixelEnabled_ = true;
    return true;
}

bool Isp::disableBadPixelRemovalImpl()
{
    RETURN_IF_FALSE(HAL_DCMIPP_PIPE_DisableISPBadPixelRemoval(&hdcmipp, DCMIPP_PIPE1) == HAL_OK);
    badPixelEnabled_ = false;
    return true;
}

bool Isp::readBadPixelCountImpl(uint32_t *count)
{
    if (count == nullptr)
        return false;

    if (HAL_DCMIPP_PIPE_GetISPRemovedBadPixelCounter(&hdcmipp, DCMIPP_PIPE1, count) == HAL_OK)
        return true;

    /* Если HAL не читает из-за состояния, берём регистр напрямую. */
    *count = hdcmipp.Instance->P1BPRSR & DCMIPP_P1BPRSR_BADCNT;
    return true;
}

bool Isp::setBadPixelAutoImpl(bool on)
{
    badPixelAuto_ = on;
    badPixelLpf_ = 0;

    if (on)
        return configBadPixelRemovalImpl(0);

    return true;
}

bool Isp::badPixelAutoStepImpl(uint32_t gainMdb)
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

bool Isp::configCropImpl(Config *config)
{
    if (config == nullptr || config->cs.hSize == 0 || config->cs.vSize == 0)
        return false;

    DCMIPP_CropConfTypeDef crop = {};
    crop.HStart = config->cs.hStart;
    crop.VStart = config->cs.vStart;
    crop.HSize = config->cs.hSize;
    crop.VSize = config->cs.vSize;
    crop.PipeArea = DCMIPP_POSITIVE_AREA;
    RETURN_IF_FALSE(HAL_DCMIPP_PIPE_SetCropConfig(&hdcmipp, pipe, &crop) == HAL_OK);
    return true;
}

bool Isp::enableCropImpl()
{
    RETURN_IF_FALSE(HAL_DCMIPP_PIPE_EnableCrop(&hdcmipp, pipe) == HAL_OK);
    return true;
}

bool Isp::disableCropImpl()
{
    RETURN_IF_FALSE(HAL_DCMIPP_PIPE_DisableCrop(&hdcmipp, pipe) == HAL_OK);
    return true;
}

bool Isp::configDownsizeImpl(Config *config)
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
    RETURN_IF_FALSE(HAL_DCMIPP_PIPE_SetDownsizeConfig(&hdcmipp, pipe, &ds) == HAL_OK);
    return true;
}

bool Isp::enableDownsizeImpl()
{
    RETURN_IF_FALSE(HAL_DCMIPP_PIPE_EnableDownsize(&hdcmipp, pipe) == HAL_OK);
    return true;
}

bool Isp::disableDownsizeImpl()
{
    RETURN_IF_FALSE(HAL_DCMIPP_PIPE_DisableDownsize(&hdcmipp, pipe) == HAL_OK);
    return true;
}

bool Isp::enableShare()
{
    if (pipe != DCMIPP_PIPE2)
        return false;

    static bool shareEnabled = false;
    if (shareEnabled)
        return true;

    RETURN_IF_FALSE(HAL_DCMIPP_PIPE_CSI_EnableShare(&hdcmipp, pipe) == HAL_OK);
    shareEnabled = true;
    return true;
}

bool Isp::enablePipe2(uint32_t addr)
{
    if (pipe != DCMIPP_PIPE2 || (addr & 0xFu) != 0)
        return false;

    return HAL_DCMIPP_CSI_PIPE_Start(&hdcmipp, pipe, DCMIPP_VIRTUAL_CHANNEL1, addr,
                                     DCMIPP_MODE_CONTINUOUS) == HAL_OK;
}

bool Isp::disablePipe2()
{
    if (pipe != DCMIPP_PIPE2)
        return false;
    return HAL_DCMIPP_CSI_PIPE_Stop(&hdcmipp, pipe, DCMIPP_VIRTUAL_CHANNEL1) == HAL_OK;
}

bool Isp::configFormatImpl(Config *config)
{
    if (config == nullptr || config->wOut == 0)
        return false;
    if (config->fmt != Out::Rgb565 && config->fmt != Out::Yuv420)
        return false;

    DCMIPP_PipeConfTypeDef pc = {};
    pc.FrameRate = DCMIPP_FRAME_RATE_ALL;
    pc.PixelPipePitch = (config->fmt == Out::Rgb565) ? config->wOut * 2u : config->wOut;
    pc.PixelPackerFormat = toHalFmt(config->fmt);
    RETURN_IF_FALSE(HAL_DCMIPP_PIPE_SetConfig(&hdcmipp, pipe, &pc) == HAL_OK);
    return true;
}

uint32_t Isp::toHalRgb(Inp inp)
{
    switch (inp) {
        case Isp::Inp::Rggb: return DCMIPP_RAWBAYER_RGGB;
        case Isp::Inp::Grbg: return DCMIPP_RAWBAYER_GRBG;
        case Isp::Inp::Gbrg: return DCMIPP_RAWBAYER_GBRG;
        case Isp::Inp::Bggr: return DCMIPP_RAWBAYER_BGGR;
    }
    return DCMIPP_RAWBAYER_RGGB;
}

uint32_t Isp::toHalFmt(Out fmt)
{
    switch (fmt) {
        case Out::Rgb565: return DCMIPP_PIXEL_PACKER_FORMAT_RGB565_1;
        case Out::Yuv420: return DCMIPP_PIXEL_PACKER_FORMAT_YUV420_3;
        default: return DCMIPP_PIXEL_PACKER_FORMAT_RGB565_1;
    }
    return DCMIPP_PIXEL_PACKER_FORMAT_RGB565_1;
}

Isp::ShiftMult Isp::gain2ShiftMult(uint32_t milli)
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
