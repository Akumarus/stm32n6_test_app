#pragma once
#include "../cam/cam.hpp"
#include "../hal/stm32/isp/pipe2.hpp"
#include "protocol.hpp"

/* Применяет команды хоста к железу и накапливает смену режимов,
   пока идёт отправка кадра. */
class CameraCommandHandler : public ProtocolHandler {
  public:
    explicit CameraCommandHandler(Cam &cam, Pipe2<&hdcmipp> &isp,
                                  Pipe2<&hdcmipp>::Config &ispConfig);

    void OnExposure(uint32_t us) override;
    void OnGain(uint32_t milliDb) override;
    void OnExposureGain(uint32_t us, uint32_t milliDb) override;
    void OnWhiteBalance(uint32_t rMilli, uint32_t gMilli, uint32_t bMilli) override;
    void OnIspExposure(uint32_t milli) override;
    void OnBlackLevel(uint32_t red, uint32_t green, uint32_t blue) override;
    void OnBlackLevelCalibrate() override;
    void OnContrastEnable(bool on) override;
    void OnContrastLut(const uint32_t *lum) override;
    void OnGammaEnable(bool on) override;
    void OnBadPixelEnable(bool on) override;
    void OnBadPixelStrength(uint32_t strength) override;
    void OnBadPixelAuto(bool on) override;
    void OnBadPixelStatus() override;
    void OnSensorMode(uint8_t mode) override;
    void OnOutputMode(uint8_t mode) override;
    void OnBitDepth(uint8_t bits) override;
    void OnVideoFormat(uint8_t format) override;

    bool TakeBadPixelStatus();
    bool TakeBlackLevelCalibration();
    bool HasPendingConfiguration() const;
    void ApplyPendingConfiguration(uint8_t &sensorMode, uint8_t &bitDepth, uint8_t &outputMode,
                                   VideoFormat &videoFormat);

  private:
    Cam &cam_;
    Pipe2<&hdcmipp> &isp_;
    Pipe2<&hdcmipp>::Config &ispConfig_;
    int pendingSensorMode_ = -1;
    int pendingBitDepth_ = -1;
    int pendingOutputMode_ = -1;
    int pendingVideoFormat_ = -1;
    bool pendingBlcCalibration_ = false;
    bool pendingBprStatus_ = false;
};
