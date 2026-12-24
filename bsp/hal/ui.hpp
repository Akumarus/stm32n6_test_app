#pragma once
#include <cstdint>

class CameraCommandHandler;

/* Состояние настроек, общее для меню на LCD и алгоритмов в App. */
struct UiState
{
    uint8_t outputMode = 0; /* 0=640x480, 1=HD, 2=FullHD, 3=2K */
    uint8_t bitDepth = 10;
    uint8_t videoFormat = 0; /* 0=RGB565, 1=YUV420 */

    bool aeAuto = false;
    uint32_t exposureUs = 30000;
    uint32_t gainCode = 0; /* 0..100, шаг 0.3 дБ */

    bool awbAuto = false;
    uint32_t wbR = 1500;
    uint32_t wbG = 1000;
    uint32_t wbB = 1800;

    int16_t ispEv10 = 0; /* -20..30 = -2.0..+3.0 EV */

    uint8_t blcR = 0;
    uint8_t blcG = 0;
    uint8_t blcB = 0;
    bool blcCalibrating = false;
    char blcStatus[40] = "BLC: idle";

    bool contrastEnable = false;
    uint8_t contrastLut[9] = {16, 16, 16, 16, 16, 16, 16, 16, 16};
    int8_t contrastPreset = 0; /* -1=user, 0..6 = CONTRAST_PRESETS */

    bool gammaEnable = false;

    bool bprEnable = true;
    bool bprAuto = false;
    uint8_t bprStrength = 3;
    uint16_t badcnt = 0;

    int16_t aeEv10 = 0; /* -30..30 = -3.0..+3.0 EV */
    uint8_t flickerIndex = 1; /* 0=off, 1=50Hz, 2=60Hz */
    bool clipWarn = false;
    bool hdr = false;
    bool hdrAuto = false; /* Автоподбор экспозиций длинного/короткого кадра */
    uint32_t hdrLongUs = 20000; /* Экспозиция длинного кадра HDR, мкс */
    uint32_t hdrShortUs = 2000; /* Экспозиция короткого кадра HDR, мкс */
};

/* Меню настроек на LCD (тач GT911): список параметров слева и FPS поверх
   превью. Все изменения сразу применяются к CameraCommandHandler. */
class Ui {
  public:
    static bool Init(CameraCommandHandler &commands);
    static void PollTouch();
    static void Update(uint32_t displayFps, uint32_t sensorFps, uint32_t encodedFps);

    static UiState &State();

    /* Обновления из App (авто-экспозиция/баланс, калибровка, BPR). */
    static void SetAutoExposure(uint32_t exposureUs, uint32_t gainCode);
    static void SetAutoWhiteBalance(uint32_t rMilli, uint32_t bMilli);
    static void SetAutoHdrExposure(uint32_t longUs, uint32_t shortUs);
    static void SetBlcResult(bool ok, uint8_t r, uint8_t g, uint8_t b);
    static void SetBadPixelStatus(uint8_t flags, uint8_t strength, uint16_t badcnt);
    static void SetSensorName(const char *name);
    static void SetHdrSupported(bool supported);
    static void SetHdrTiming(uint32_t mergeMs, uint32_t encodeMs);
    static void SetHdrDetailTiming(uint32_t dmaMs, uint32_t cpuMs);
    static void NotifyConfigChanged();
};
