#include "isp.hpp"
#include "../macro.hpp"
#include "stm32n6xx_hal_dcmipp.h"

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
    DCMIPP_ExposureConfTypeDef wb{};

    const auto [shiftRed, multRed] = gain2ShiftMult(config->wb.red);
    const auto [shiftGreen, multGreen] = gain2ShiftMult(config->wb.green);
    const auto [shiftBlue, multBlue] = gain2ShiftMult(config->wb.blue);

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
    RETURN_IF_FALSE(HAL_DCMIPP_PIPE_EnableISPExposure(&hdcmipp, DCMIPP_PIPE1) != HAL_OK);
    return true;
}

bool Isp::disableWhiteBalanceImpl()
{
    RETURN_IF_FALSE(HAL_DCMIPP_PIPE_DisableISPExposure(&hdcmipp, DCMIPP_PIPE1) != HAL_OK);
    return true;
}

uint32_t Isp::toHalRgb(Isp::Inp inp)
{
    switch (inp) {
        case Isp::Inp::Rggb: return DCMIPP_RAWBAYER_RGGB;
        case Isp::Inp::Grbg: return DCMIPP_RAWBAYER_GRBG;
        case Isp::Inp::Gbrg: return DCMIPP_RAWBAYER_GBRG;
        case Isp::Inp::Bggr: return DCMIPP_RAWBAYER_BGGR;
    }
    return DCMIPP_RAWBAYER_RGGB;
}

Isp::ShiftMult Isp::gain2ShiftMult(uint32_t milli)
{
    if (milli < 100u) {
        milli = 100u;
    }

    if (milli > 8000u) {
        milli = 8000u;
    }

    uint32_t v = (milli * 128u + 500u) / 1000u;
    uint8_t shift = 0;
    while (v > 255u) {
        v = (v + 1u) / 2u;
        shift++;
    }
    return {shift, static_cast<uint8_t>(v)};
}
