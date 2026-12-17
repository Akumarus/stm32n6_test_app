#include "camera_command_handler.hpp"
#include "../hal/stm32/isp/stats/bpc_auto.hpp"

CameraCommandHandler::CameraCommandHandler(Cam &cam, Pipe2<&hdcmipp> &isp,
                                           Pipe2<&hdcmipp>::Config &ispConfig)
    : cam_(cam), isp_(isp), ispConfig_(ispConfig)
{
}

void CameraCommandHandler::OnExposure(uint32_t us)
{
    cam_.setExposure(us);
}

void CameraCommandHandler::OnGain(uint32_t milliDb)
{
    cam_.setGain(milliDb);
}

void CameraCommandHandler::OnExposureGain(uint32_t us, uint32_t milliDb)
{
    cam_.setExposureGain(us, milliDb);
}

void CameraCommandHandler::OnWhiteBalance(uint32_t rMilli, uint32_t gMilli, uint32_t bMilli)
{
    ispConfig_.wb.red = rMilli;
    ispConfig_.wb.green = gMilli;
    ispConfig_.wb.blue = bMilli;
    isp_.wb().config(&ispConfig_.wb, ispConfig_.exposure);
}

void CameraCommandHandler::OnIspExposure(uint32_t milli)
{
    ispConfig_.exposure = milli;
    isp_.wb().config(&ispConfig_.wb, ispConfig_.exposure);
}

void CameraCommandHandler::OnBlackLevel(uint32_t red, uint32_t green, uint32_t blue)
{
    ispConfig_.blackLevel.red = uint8_t(red);
    ispConfig_.blackLevel.green = uint8_t(green);
    ispConfig_.blackLevel.blue = uint8_t(blue);
    isp_.blc().config(&ispConfig_.blackLevel);
    isp_.blc().enable();
}

void CameraCommandHandler::OnBlackLevelCalibrate()
{
    pendingBlcCalibration_ = true;
}

void CameraCommandHandler::OnContrastEnable(bool on)
{
    ispConfig_.contrastEnabled = on;
    if (on)
        isp_.contrast().enable();
    else
        isp_.contrast().disable();
}

void CameraCommandHandler::OnContrastLut(const uint32_t *lum)
{
    if (lum == nullptr)
        return;
    for (uint8_t i = 0; i < 9; ++i)
        ispConfig_.contrast.lum[i] = uint8_t(lum[i] > 63u ? 63u : lum[i]);
    isp_.contrast().config(&ispConfig_.contrast);
}

void CameraCommandHandler::OnGammaEnable(bool on)
{
    ispConfig_.gammaEnabled = on;
    if (on)
        isp_.gamma().enable();
    else
        isp_.gamma().disable();
}

void CameraCommandHandler::OnBadPixelEnable(bool on)
{
    ispConfig_.badPixel.enabled = on;
    if (on)
        isp_.bpc().enable();
    else
        isp_.bpc().disable();
}

void CameraCommandHandler::OnBadPixelStrength(uint32_t strength)
{
    ispConfig_.badPixel.strength = uint8_t(strength > 255u ? 255u : strength);
    BpcAuto<Pipe2<&hdcmipp>>::set(isp_, false);
    isp_.bpc().config(strength);
}

void CameraCommandHandler::OnBadPixelAuto(bool on)
{
    BpcAuto<Pipe2<&hdcmipp>>::set(isp_, on);
}

void CameraCommandHandler::OnBadPixelStatus()
{
    pendingBprStatus_ = true;
}

void CameraCommandHandler::OnSensorMode(uint8_t mode)
{
    pendingSensorMode_ = mode;
}

void CameraCommandHandler::OnOutputMode(uint8_t mode)
{
    pendingOutputMode_ = mode;
}

void CameraCommandHandler::OnBitDepth(uint8_t bits)
{
    pendingBitDepth_ = bits;
}

void CameraCommandHandler::OnVideoFormat(uint8_t format)
{
    if (format <= 1)
        pendingVideoFormat_ = int(format);
}

bool CameraCommandHandler::TakeBadPixelStatus()
{
    const bool pending = pendingBprStatus_;
    pendingBprStatus_ = false;
    return pending;
}

bool CameraCommandHandler::TakeBlackLevelCalibration()
{
    const bool pending = pendingBlcCalibration_;
    pendingBlcCalibration_ = false;
    return pending;
}

bool CameraCommandHandler::HasPendingConfiguration() const
{
    return pendingSensorMode_ >= 0 || pendingBitDepth_ >= 0 || pendingOutputMode_ >= 0 ||
           pendingVideoFormat_ >= 0;
}

void CameraCommandHandler::ApplyPendingConfiguration(uint8_t &sensorMode, uint8_t &bitDepth,
                                                     uint8_t &outputMode,
                                                     VideoFormat &videoFormat)
{
    if (pendingSensorMode_ >= 0)
        sensorMode = uint8_t(pendingSensorMode_);
    if (pendingBitDepth_ >= 0)
        bitDepth = uint8_t(pendingBitDepth_);
    if (pendingOutputMode_ >= 0)
        outputMode = uint8_t(pendingOutputMode_);
    if (pendingVideoFormat_ >= 0)
        videoFormat = VideoFormat(pendingVideoFormat_);
    pendingSensorMode_ = pendingBitDepth_ = pendingOutputMode_ = pendingVideoFormat_ = -1;
}
