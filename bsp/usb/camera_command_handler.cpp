#include "camera_command_handler.hpp"
#include "../hal/stm32/isp/stats/bpc_auto.hpp"

CameraCommandHandler::CameraCommandHandler(Cam &cam) : cam_(cam) {}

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
    auto &cfg = cam_.config();
    cfg.wb.red = rMilli;
    cfg.wb.green = gMilli;
    cfg.wb.blue = bMilli;
    cam_.isp().wb().config(&cfg.wb, cfg.exposure);
}

void CameraCommandHandler::OnIspExposure(uint32_t milli)
{
    auto &cfg = cam_.config();
    cfg.exposure = milli;
    cam_.isp().wb().config(&cfg.wb, cfg.exposure);
}

void CameraCommandHandler::OnBlackLevel(uint32_t red, uint32_t green, uint32_t blue)
{
    auto &cfg = cam_.config();
    cfg.blackLevel.red = uint8_t(red);
    cfg.blackLevel.green = uint8_t(green);
    cfg.blackLevel.blue = uint8_t(blue);
    cam_.isp().blc().config(&cfg.blackLevel);
    cam_.isp().blc().enable();
}

void CameraCommandHandler::OnBlackLevelCalibrate()
{
    pendingBlcCalibration_ = true;
}

void CameraCommandHandler::OnContrastEnable(bool on)
{
    cam_.config().contrastEnabled = on;
    if (on)
        cam_.isp().contrast().enable();
    else
        cam_.isp().contrast().disable();
}

void CameraCommandHandler::OnContrastLut(const uint32_t *lum)
{
    if (lum == nullptr)
        return;
    auto &cfg = cam_.config();
    for (uint8_t i = 0; i < 9; ++i)
        cfg.contrast.lum[i] = uint8_t(lum[i] > 63u ? 63u : lum[i]);
    cam_.isp().contrast().config(&cfg.contrast);
}

void CameraCommandHandler::OnGammaEnable(bool on)
{
    cam_.config().gammaEnabled = on;
    if (on)
        cam_.isp().gamma().enable();
    else
        cam_.isp().gamma().disable();
}

void CameraCommandHandler::OnBadPixelEnable(bool on)
{
    cam_.config().badPixel.enabled = on;
    if (on) {
        cam_.isp().bpc().config(cam_.config().badPixel.strength);
        cam_.isp().bpc().enable();
    } else {
        cam_.isp().bpc().disable();
    }
}

void CameraCommandHandler::OnBadPixelStrength(uint32_t strength)
{
    cam_.config().badPixel.strength = uint8_t(strength > 255u ? 255u : strength);
    BpcAuto<Pipe1<&hdcmipp>>::set(cam_.isp(), false);
    cam_.isp().bpc().config(strength);
}

void CameraCommandHandler::OnBadPixelAuto(bool on)
{
    BpcAuto<Pipe1<&hdcmipp>>::set(cam_.isp(), on);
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
