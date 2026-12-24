#pragma once
/* cdc.hpp тянет newlib-овый size_t, а jpegencapi.h (basetype.h) объявляет
   свой; поэтому cdc.hpp должен идти до hal/jpeg.hpp. */
#include "cdc.hpp"
#include "hal/jpeg.hpp"
#include "isp/pipe1.hpp"
#include "isp/pipe2.hpp"
#include "timer.hpp"
#include "ui.hpp"
#include "usb/camera_command_handler.hpp"
#include "usb/protocol.hpp"
#include "video/cam.hpp"
#include "video/video.hpp"
#include <cstdint>

class App {
  public:
    App() = default;
    ~App() = default;

    void Init();
    void Run();

  private:
    static constexpr uintptr_t JpgImageAddr = 0x91000000u;
    static constexpr uint32_t JpgImageLen = 4u * 1024u * 1024u;

    Video<Pipe1<&hdcmipp>> cameraVideo;
    Video<Pipe2<&hdcmipp>> display;
    Cam camera{cameraVideo};
    CameraCommandHandler commands{camera};
    Protocol protocol;
    Jpeg jpeg;

    uint8_t sensorMode = 0;
    uint8_t bitDepth = 10;
    uint8_t outputMode = 0;
    VideoFormat videoFormat = VideoFormat::Rgb565;
    uint32_t encodedFrames = 0;
    PeriodTimer fps{1000u};
    PeriodTimer bpr{500u};

    /* Авто-экспозиция / авто-WB по превью (аналог camera.py). */
    uint32_t aeNextMs = 0;
    uint32_t awbNextMs = 0;
    uint32_t aeHoldUntilMs = 0;
    uint32_t awbHoldUntilMs = 0;
    bool aeLumaValid = false;
    bool awbValid = false;
    float aeLuma = 0.0f;
    float aeHi = 0.0f;
    bool prevAeAuto = false;
    bool prevAwbAuto = false;
    bool displayGamma = false;
    uint32_t lastClipMs = 0;

    /* Аппаратный HDR (IMX662 Clear HDR): VC0/VC1 в два буфера и слияние. */
    bool hdrActive = false;
    bool hdrFramePending = false;
    uint8_t hdrTarget = 0;
    uint32_t hdrLastSeq = 0;
    uint32_t hdrFpsSeq = 0;
    uint32_t hdrMergedFrames = 0;
    uint32_t hdrMergeMs = 0;
    uint32_t hdrEncodeMs = 0;
    uint32_t hdrDmaMs = 0;
    uint32_t hdrCpuMs = 0;
    uint32_t appliedHdrLongUs = 0;
    uint32_t appliedHdrShortUs = 0;
    uint32_t hdrLongHist[64] = {};
    uint32_t hdrShortHist[64] = {};
    uint32_t hdrHistSamples = 0;
    uint32_t hdrAutoLastMs = 0;
    bool hdrAutoWas = false;
    const uint8_t *hdrFrameBuffer = nullptr;

    void ApplyPipeline();
    void HandleConfiguration();
    void HandleBlackLevelCalibration();
    void HandleBadPixelStatus();
    void HandleVideoFrame();
    void EncodeHdrFrame(const uint8_t *buffer);
    void MergeHdrFrame();
    void HandleAuto(uint32_t now);
    void HandleHdr(uint32_t now);
    void HandleHdrAuto(uint32_t now);
    void ResetHdrStats();
    void HandleClipWarn(uint32_t now);
    void HandleDisplayGamma();
};
