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

bool Isp::configExposureImpl(Config *config)
{
    DCMIPP_ExposureConfTypeDef wb = {0};
    wb.ShiftRed = 0;
    wb.MultiplierRed = 128;
    wb.ShiftGreen = 0;
    wb.MultiplierGreen = 128;
    wb.ShiftBlue = 0;
    wb.MultiplierBlue = 128;
    RETURN_IF_FALSE(HAL_DCMIPP_PIPE_SetISPExposureConfig(&hdcmipp, DCMIPP_PIPE1, &wb) == HAL_OK);

    return true;
}

bool Isp::enableExposureImpl()
{
    RETURN_IF_FALSE(HAL_DCMIPP_PIPE_EnableISPExposure(&hdcmipp, DCMIPP_PIPE1) != HAL_OK);
    return true;
}

bool Isp::disableExposureImpl()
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