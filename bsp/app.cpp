#include "app.hpp"
#include "csi.hpp"
#include "display.hpp"
#include "gpio.h"
#include "isp/stats/blc_calibration.hpp"
#include "isp/stats/bpc_auto.hpp"
#include "macro.hpp"
#include "main.h"
#include "psram.hpp"
#include "touch.hpp"
#include "ui.hpp"
#include <cmath>
#include <cstring>

namespace {

constexpr uint32_t DisplayPixels = Display::Width * Display::Height;
constexpr uint32_t DisplayBytes = DisplayPixels * 2u;

/* Константы авто-экспозиции/авто-WB (как в camera.py). */
constexpr float AeTarget = 108.0f;
constexpr float AeDeadband = 8.0f;
constexpr uint32_t AeIntervalMs = 250;
constexpr float AeEmaAlpha = 0.35f;
constexpr float AeMaxStep = 1.6f;
constexpr float AeHighlightMax = 250.0f;
constexpr float AeMinMean = 90.0f;
constexpr uint32_t SettleMs = 160;
constexpr uint32_t AwbIntervalMs = 400;
constexpr float AwbAlpha = 0.4f;

constexpr uint32_t ExpMinUs = 10;
constexpr uint32_t ExpMaxUs = 33000;
constexpr uint32_t GainMaxCode = 100;

struct PreviewStats
{
    float mean = 0.0f;
    float p99 = 0.0f;
    uint32_t maskCount = 0;
    float mr = 0.0f;
    float mg = 0.0f;
    float mb = 0.0f;
};

uint32_t ClampExposure(uint32_t us)
{
    if (us < ExpMinUs)
        return ExpMinUs;
    if (us > ExpMaxUs)
        return ExpMaxUs;
    return us;
}

uint32_t FlickerStep()
{
    switch (Ui::State().flickerIndex) {
        case 1: return 10000;
        case 2: return 8333;
        default: return 0;
    }
}

uint32_t SnapExposure(uint32_t us, uint32_t step)
{
    us = ClampExposure(us);
    if (step == 0)
        return us;
    uint32_t k = (us + step / 2u) / step;
    while (k > 0 && k * step > ExpMaxUs)
        --k;
    if (k == 0)
        return step;
    return k * step;
}

void SamplePreview(PreviewStats &s)
{
    const uint16_t *pixels = reinterpret_cast<const uint16_t *>(Display::FrameBuffer());
    uint32_t hist[256] = {};
    uint64_t sum = 0;
    uint64_t sumR = 0;
    uint64_t sumG = 0;
    uint64_t sumB = 0;
    uint32_t n = 0;
    uint32_t mask = 0;

    for (uint32_t y = 0; y < Display::Height; y += 4) {
        const uint16_t *row = pixels + y * Display::Width;
        for (uint32_t x = 0; x < Display::Width; x += 4) {
            const uint16_t v = row[x];
            const uint32_t r5 = (v >> 11) & 0x1Fu;
            const uint32_t g6 = (v >> 5) & 0x3Fu;
            const uint32_t b5 = v & 0x1Fu;
            const uint32_t r = (r5 << 3) | (r5 >> 2);
            const uint32_t g = (g6 << 2) | (g6 >> 4);
            const uint32_t b = (b5 << 3) | (b5 >> 2);
            const uint32_t luma = (77u * r + 150u * g + 29u * b) >> 8;
            hist[luma]++;
            sum += luma;
            ++n;
            if (luma > 20u && luma < 235u) {
                sumR += r;
                sumG += g;
                sumB += b;
                ++mask;
            }
        }
    }

    if (n == 0)
        return;
    s.mean = float(sum) / float(n);
    const uint32_t target = uint32_t((uint64_t(n) * 999u) / 1000u);
    uint32_t acc = 0;
    uint32_t p = 255;
    for (uint32_t i = 0; i < 256; ++i) {
        acc += hist[i];
        if (acc >= target) {
            p = i;
            break;
        }
    }
    s.p99 = float(p);
    s.maskCount = mask;
    if (mask > 0) {
        s.mr = float(sumR) / float(mask);
        s.mg = float(sumG) / float(mask);
        s.mb = float(sumB) / float(mask);
    }
}

float ClampF(float v, float lo, float hi)
{
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

void CombineHdr(const uint8_t *longBuf, const uint8_t *shortBuf, uint8_t *outBuf, uint32_t longUs,
                uint32_t shortUs)
{
    const uint16_t *a16 = reinterpret_cast<const uint16_t *>(longBuf);
    const uint16_t *b16 = reinterpret_cast<const uint16_t *>(shortBuf);
    uint16_t *out = reinterpret_cast<uint16_t *>(outBuf);

    /* Подгоняем яркость короткой экспозиции под длинную по средним тонам. */
    double sumA = 0.0;
    double sumB = 0.0;
    uint32_t overlap = 0;
    for (uint32_t i = 0; i < DisplayPixels; i += 3u) {
        const uint16_t va = a16[i];
        const uint16_t vb = b16[i];
        const float la =
            (0.299f * float((va >> 11) & 31u) / 31.0f + 0.587f * float((va >> 5) & 63u) / 63.0f +
             0.114f * float(va & 31u) / 31.0f);
        const float lb =
            (0.299f * float((vb >> 11) & 31u) / 31.0f + 0.587f * float((vb >> 5) & 63u) / 63.0f +
             0.114f * float(vb & 31u) / 31.0f);
        if (la > 0.08f && la < 0.70f && lb > 0.05f) {
            sumA += la;
            sumB += lb;
            ++overlap;
        }
    }

    float scale = 1.0f;
    if (overlap > 100u && sumB > 1e-4)
        scale = float(sumA / sumB);
    else
        scale = std::pow(float(longUs) / float(shortUs > 0 ? shortUs : 1u), 0.7f);
    scale = ClampF(scale, 1.0f, 10.0f);

    for (uint32_t i = 0; i < DisplayPixels; ++i) {
        const uint16_t va = a16[i];
        const uint16_t vb = b16[i];

        float ar = float((va >> 11) & 31u) / 31.0f;
        float ag = float((va >> 5) & 63u) / 63.0f;
        float ab = float(va & 31u) / 31.0f;
        float br = float((vb >> 11) & 31u) / 31.0f;
        float bg = float((vb >> 5) & 63u) / 63.0f;
        float bb = float(vb & 31u) / 31.0f;

        const float la = 0.299f * ar + 0.587f * ag + 0.114f * ab;
        br = ClampF(br * scale, 0.0f, 1.0f);
        bg = ClampF(bg * scale, 0.0f, 1.0f);
        bb = ClampF(bb * scale, 0.0f, 1.0f);

        const float w = ClampF((la - 0.65f) / 0.30f, 0.0f, 1.0f);
        const float r = ar * (1.0f - w) + br * w;
        const float g = ag * (1.0f - w) + bg * w;
        const float b = ab * (1.0f - w) + bb * w;

        const uint32_t r5 = uint32_t(ClampF(r, 0.0f, 1.0f) * 31.0f + 0.5f);
        const uint32_t g6 = uint32_t(ClampF(g, 0.0f, 1.0f) * 63.0f + 0.5f);
        const uint32_t b5 = uint32_t(ClampF(b, 0.0f, 1.0f) * 31.0f + 0.5f);
        out[i] = uint16_t((r5 << 11) | (g6 << 5) | b5);
    }
}

} // namespace

static OutputResolution PreviewResolution(const OutputResolution &in)
{
    OutputResolution res = in;
    res.width = Display::Width;
    res.height = Display::Height;

    uint32_t cropW = in.activeWidth;
    uint32_t cropH = uint32_t(((uint64_t)in.activeWidth * res.height + res.width / 2u) / res.width);
    if (cropH > in.activeHeight) {
        cropH = in.activeHeight;
        cropW = uint32_t(((uint64_t)in.activeHeight * res.width + res.height / 2u) / res.height);
    }
    if (cropW > in.activeWidth)
        cropW = in.activeWidth;
    if (cropH > in.activeHeight)
        cropH = in.activeHeight;
    cropW = (cropW + 1u) & ~1u;
    cropH = (cropH + 1u) & ~1u;
    if (cropW > in.activeWidth)
        cropW = in.activeWidth & ~1u;
    if (cropH > in.activeHeight)
        cropH = in.activeHeight & ~1u;
    res.cropWidth = cropW;
    res.cropHeight = cropH;
    res.cropStartX = (in.activeStartX + (in.activeWidth - cropW) / 2u) & ~1u;
    res.cropStartY = (in.activeStartY + (in.activeHeight - cropH) / 2u) & ~1u;
    return res;
}

/* VENC требует, чтобы входные и выходные буферы были в некэшируемой памяти:
   он пишет и читает их своим bus-master'ом в обход D-кэша CPU. */
static void MpuConfigPsramNonCacheable()
{
    MPU_Attributes_InitTypeDef attr = {};
    attr.Number = MPU_ATTRIBUTES_NUMBER0;
    attr.Attributes = INNER_OUTER(MPU_NOT_CACHEABLE);

    HAL_MPU_Disable();
    HAL_MPU_ConfigMemoryAttributes(&attr);

    MPU_Region_InitTypeDef region = {};
    region.Enable = MPU_REGION_ENABLE;
    region.Number = MPU_REGION_NUMBER0;
    region.BaseAddress = 0x90000000u;
    region.LimitAddress = 0x91FFFFFFu;
    region.AttributesIndex = MPU_ATTRIBUTES_NUMBER0;
    region.AccessPermission = MPU_REGION_ALL_RW;
    region.DisableExec = MPU_INSTRUCTION_ACCESS_DISABLE;
    region.IsShareable = MPU_ACCESS_NOT_SHAREABLE;
    HAL_MPU_ConfigRegion(&region);

    HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);
}

void App::Init()
{
    HAL_Init();
    SCB_EnableICache();
    SCB_EnableDCache();
    MpuConfigPsramNonCacheable();
    SystemClock_Config();
    MX_GPIO_Init();

    Psram psram;
    psram.Init();
    Cdc::Init();

    BpcAuto<Pipe1<&hdcmipp>>::set(camera.isp(), false);

    SystemIsolation_Config();

    /* Тач инициализируем до LCD: сброс GT911 использует общую с LCD линию PE1. */
    Touch::Init();
    Display::Init();
    Ui::Init(commands);

    camera.probe();
    const OutputResolution bootRes = Protocol::ResolveOutput(0, 0, camera.sensorType());
    camera.init(bootRes, videoFormat);

    /* Начальные значения меню — те же, что camera.py отправляет при подключении. */
    {
        const UiState &st = Ui::State();
        uint32_t lut[9];
        for (uint8_t i = 0; i < 9; ++i) lut[i] = st.contrastLut[i];
        commands.OnWhiteBalance(st.wbR, st.wbG, st.wbB);
        commands.OnIspExposure(1000);
        commands.OnBlackLevel(st.blcR, st.blcG, st.blcB);
        commands.OnContrastLut(lut);
        commands.OnContrastEnable(st.contrastEnable);
        commands.OnGammaEnable(st.gammaEnable);
        commands.OnBadPixelEnable(st.bprEnable);
        commands.OnBadPixelStrength(st.bprStrength);
        commands.OnExposure(st.exposureUs);
        commands.OnGain(st.gainCode * 300u);
    }

    camera.startCapture();

    const OutputResolution displayRes = PreviewResolution(bootRes);
    display.init(displayRes, VideoFormat::Rgb565, uint32_t(uintptr_t(Display::FrameBuffer())));
    display.startStream();
    displayGamma = false;

    jpeg.Init(camera.width(), camera.height(), 82, videoFormat);

    const uint32_t now = HAL_GetTick();
    fps.Reset(now);
    bpr.Reset(now);
    aeNextMs = 0;
    awbNextMs = 0;
    aeHoldUntilMs = now + SettleMs;
    awbHoldUntilMs = now + SettleMs;
    lastClipMs = 0;
}

void App::Run()
{
    ux_system_tasks_run();

    const uint32_t now = HAL_GetTick();
    Ui::PollTouch();

    if (fps.Take(now)) {
        Ui::Update(Csi1::TakePipe2Frames(), Csi1::TakePipe1Frames(), encodedFrames);
        encodedFrames = 0;
    }

    if (bpr.Take(now)) {
        BpcAuto<Pipe1<&hdcmipp>>::step(camera.isp(), camera.gainMdb());
        uint32_t bad = 0;
        auto &pipe = camera.isp();
        (void)pipe.bpc().readCount(&bad);
        const uint8_t flags = uint8_t((pipe.bpc().isEnabled() ? 1u : 0u) |
                                      (BpcAuto<Pipe1<&hdcmipp>>::isEnabled() ? 2u : 0u));
        Ui::SetBadPixelStatus(flags, uint8_t(pipe.bpc().strength()), uint16_t(bad));
    }

    HandleAuto(now);
    HandleHdr(now);
    HandleClipWarn(now);
    HandleDisplayGamma();

    protocol.Poll(commands);

    /* Локальные операции из меню не должны ждать освобождения USB:
       если хост не читает CDC, кадр может висеть в отправке бесконечно. */
    if (commands.HasPendingConfiguration())
        HandleConfiguration();
    if (commands.TakeBlackLevelCalibration())
        HandleBlackLevelCalibration();
    if (commands.TakeBadPixelStatus())
        HandleBadPixelStatus();
    if (!protocol.IsSending() && Csi1::IsReady())
        HandleVideoFrame();

    if (protocol.IsSending())
        protocol.PollFrame();
}

void App::HandleConfiguration()
{
    commands.ApplyPendingConfiguration(sensorMode, bitDepth, outputMode, videoFormat);

    if (hdrActive) {
        Display::ShowVideoBuffer(Display::FrameBuffer());
        hdrActive = false;
    }

    const OutputResolution res =
        Protocol::ResolveOutput(outputMode, sensorMode, camera.sensorType());
    display.stop();
    camera.stop();
    camera.setMode(sensorMode, bitDepth);
    camera.configure(res, videoFormat);
    jpeg.Init(camera.width(), camera.height(), 82, videoFormat);
    camera.startCapture();

    const OutputResolution displayRes = PreviewResolution(res);
    display.init(displayRes, VideoFormat::Rgb565, uint32_t(uintptr_t(Display::FrameBuffer())));
    display.startStream();
    displayGamma = false;

    /* Синхронизировать состояние меню с фактическими режимами. */
    Ui::State().outputMode = outputMode;
    Ui::State().bitDepth = bitDepth;
    Ui::State().videoFormat = uint8_t(videoFormat);
    Ui::NotifyConfigChanged();

    const uint32_t now = HAL_GetTick();
    aeLumaValid = false;
    awbValid = false;
    aeNextMs = now + AeIntervalMs;
    awbNextMs = now + AwbIntervalMs;
    aeHoldUntilMs = now + SettleMs;
    awbHoldUntilMs = now + SettleMs;
}

void App::HandleBlackLevelCalibration()
{
    const OutputResolution raw =
        Protocol::ResolveOutput(outputMode, sensorMode, camera.sensorType());
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;

    camera.stop();
    bool started = camera.startStream();
    bool ok = false;
    if (started)
        ok = BlcCalibration<Pipe1<&hdcmipp>>::calibrate(camera.isp(), raw.sensorWidth,
                                                        raw.sensorHeight, bitDepth, &r, &g, &b);
    if (ok)
        camera.config().blackLevel = IspTypes::BlackLevel(r, g, b);
    camera.stop();
    camera.startCapture();

    Ui::SetBlcResult(ok, r, g, b);
    protocol.StartBlackLevelFrame(ok, r, g, b);
}

void App::HandleBadPixelStatus()
{
    uint32_t bad = 0;
    auto &pipe = camera.isp();
    (void)pipe.bpc().readCount(&bad);
    const uint8_t flags = uint8_t((pipe.bpc().isEnabled() ? 1u : 0u) |
                                  (BpcAuto<Pipe1<&hdcmipp>>::isEnabled() ? 2u : 0u));
    Ui::SetBadPixelStatus(flags, uint8_t(pipe.bpc().strength()), uint16_t(bad));
    protocol.StartBadPixelFrame(flags, uint8_t(pipe.bpc().strength()), uint16_t(bad));
}

void App::HandleVideoFrame()
{
    uint8_t *jpgImage = reinterpret_cast<uint8_t *>(JpgImageAddr);
    uint32_t len = 0;
    if (videoFormat == VideoFormat::Rgb565) {
        len = jpeg.EncodeRgb(camera.frameBuffer(), jpgImage, JpgImageLen);
    } else {
        uint8_t *y = camera.frameBuffer();
        uint8_t *v = y + camera.rawImageYLen();
        uint8_t *u = v + camera.rawImageCLen();
        len = jpeg.Encode(y, u, v, jpgImage, JpgImageLen);
    }
    camera.startCapture();
    if (len) {
        ++encodedFrames;
        protocol.StartJpegFrame(jpgImage, len, uint16_t(camera.width()), uint16_t(camera.height()));
    }
}

void App::HandleAuto(uint32_t now)
{
    UiState &st = Ui::State();

    if (st.aeAuto != prevAeAuto) {
        prevAeAuto = st.aeAuto;
        aeLumaValid = false;
        aeNextMs = now + AeIntervalMs;
        aeHoldUntilMs = now + SettleMs;
    }
    if (st.awbAuto != prevAwbAuto) {
        prevAwbAuto = st.awbAuto;
        awbValid = false;
        awbNextMs = now + AwbIntervalMs;
        awbHoldUntilMs = now + SettleMs;
    }

    if (st.hdr || (!st.aeAuto && !st.awbAuto))
        return;

    const bool aeDue = st.aeAuto && now >= aeNextMs && now >= aeHoldUntilMs;
    const bool awbDue = st.awbAuto && now >= awbNextMs && now >= awbHoldUntilMs;
    if (!aeDue && !awbDue)
        return;

    PreviewStats stats;
    SamplePreview(stats);

    if (aeDue) {
        aeNextMs = now + AeIntervalMs;
        if (stats.mean > 0.0f) {
            if (!aeLumaValid) {
                aeLuma = stats.mean;
                aeHi = stats.p99;
                aeLumaValid = true;
            } else {
                aeLuma = (1.0f - AeEmaAlpha) * aeLuma + AeEmaAlpha * stats.mean;
                aeHi = (1.0f - AeEmaAlpha) * aeHi + AeEmaAlpha * stats.p99;
            }

            const float ev = float(st.aeEv10) / 10.0f;
            const float evScale = std::pow(2.0f, ev);
            const float target = ClampF(AeTarget * evScale, 20.0f, 230.0f);
            const float minMean = ClampF(AeMinMean * evScale, 30.0f, 200.0f);

            float ratio = 1.0f;
            if (std::fabs(aeLuma - target) > AeDeadband)
                ratio = target / (aeLuma > 1.0f ? aeLuma : 1.0f);

            if (aeHi > AeHighlightMax) {
                float hiRatio = AeHighlightMax / (aeHi > 1.0f ? aeHi : 1.0f);
                const float floorRatio = minMean / (aeLuma > 1.0f ? aeLuma : 1.0f);
                if (hiRatio < floorRatio)
                    hiRatio = floorRatio;
                if (hiRatio < ratio)
                    ratio = hiRatio;
            }

            if (ratio < 1.0f / AeMaxStep)
                ratio = 1.0f / AeMaxStep;
            if (ratio > AeMaxStep)
                ratio = AeMaxStep;

            if (std::fabs(ratio - 1.0f) >= 0.01f) {
                const uint32_t exp = st.exposureUs;
                const uint32_t code = st.gainCode;
                const uint32_t newExp =
                    SnapExposure(uint32_t(float(exp) * ratio + 0.5f), FlickerStep());
                const float achieved = float(newExp) / float(exp > 0 ? exp : 1u);
                const float rest = ratio / achieved;

                uint32_t newCode = code;
                if (std::fabs(rest - 1.0f) > 0.02f) {
                    int32_t delta =
                        int32_t(20.0f * std::log10(rest) / 0.3f + (rest >= 1.0f ? 0.5f : -0.5f));
                    if (delta < -8)
                        delta = -8;
                    if (delta > 8)
                        delta = 8;
                    int32_t v = int32_t(code) + delta;
                    if (v < 0)
                        v = 0;
                    if (v > int32_t(GainMaxCode))
                        v = int32_t(GainMaxCode);
                    newCode = uint32_t(v);
                }

                if (newExp != exp || newCode != code) {
                    Ui::SetAutoExposure(newExp, newCode);
                    commands.OnExposure(newExp);
                    commands.OnGain(newCode * 300u);
                    aeLumaValid = false;
                    aeHoldUntilMs = now + SettleMs;
                }
            }
        }
    }

    if (awbDue) {
        awbNextMs = now + AwbIntervalMs;
        if (stats.maskCount >= 50 && stats.mr > 1.0f && stats.mg > 1.0f && stats.mb > 1.0f) {
            float ratioR = ClampF(stats.mg / stats.mr, 0.5f, 2.0f);
            float ratioB = ClampF(stats.mg / stats.mb, 0.5f, 2.0f);
            float nr = float(st.wbR) * std::pow(ratioR, AwbAlpha);
            float nb = float(st.wbB) * std::pow(ratioB, AwbAlpha);
            if (nr < 250.0f)
                nr = 250.0f;
            if (nr > 4000.0f)
                nr = 4000.0f;
            if (nb < 250.0f)
                nb = 250.0f;
            if (nb > 4000.0f)
                nb = 4000.0f;
            const uint32_t r = uint32_t(nr + 0.5f);
            const uint32_t b = uint32_t(nb + 0.5f);
            if (r != st.wbR || b != st.wbB) {
                Ui::SetAutoWhiteBalance(r, b);
                commands.OnWhiteBalance(r, st.wbG, b);
                awbHoldUntilMs = now + SettleMs;
            }
        }
    }
}

void App::StartHdr(uint32_t now)
{
    const UiState &st = Ui::State();
    const uint32_t cur = ClampExposure(st.exposureUs);
    uint32_t longUs = FlickerStep() > 0 ? SnapExposure(cur, FlickerStep()) : cur;
    longUs = ClampExposure(longUs);
    if (longUs <= ExpMinUs)
        longUs = ExpMinUs + 1;
    uint32_t shortUs = longUs / 8u;
    if (shortUs < ExpMinUs)
        shortUs = ExpMinUs;
    if (shortUs >= longUs)
        shortUs = ExpMinUs;
    if (shortUs >= longUs)
        shortUs = longUs / 2u;

    hdrLongUs = longUs;
    hdrShortUs = shortUs;
    hdrPhase = 0;
    hdrTarget = 0;
    hdrActive = true;
    hdrDeadlineMs = now + SettleMs;
    commands.OnGain(st.gainCode * 300u);
    commands.OnExposure(hdrLongUs);
}

void App::StopHdr()
{
    if (!hdrActive)
        return;
    hdrActive = false;
    Display::ShowVideoBuffer(Display::FrameBuffer());
    const UiState &st = Ui::State();
    commands.OnExposure(st.exposureUs);
    commands.OnGain(st.gainCode * 300u);
}

void App::HandleHdr(uint32_t now)
{
    const bool want = Ui::State().hdr;
    if (want && !hdrActive) {
        StartHdr(now);
        return;
    }
    if (!want && hdrActive) {
        StopHdr();
        return;
    }
    if (!hdrActive || now < hdrDeadlineMs)
        return;

    if (hdrPhase == 0) {
        memcpy(Display::HdrLongBuffer(), Display::FrameBuffer(), DisplayBytes);
        commands.OnExposure(hdrShortUs);
        hdrPhase = 1;
        hdrDeadlineMs = now + SettleMs;
    } else {
        uint8_t *target = Display::HdrCombineBuffer(hdrTarget);
        CombineHdr(Display::HdrLongBuffer(), Display::FrameBuffer(), target, hdrLongUs, hdrShortUs);
        Display::ShowVideoBuffer(target);
        hdrTarget ^= 1u;
        commands.OnExposure(hdrLongUs);
        hdrPhase = 0;
        hdrDeadlineMs = now + SettleMs;
    }
}

void App::HandleClipWarn(uint32_t now)
{
    if (!Ui::State().clipWarn || hdrActive)
        return;
    if (now - lastClipMs < 100u)
        return;
    lastClipMs = now;

    uint16_t *pixels = reinterpret_cast<uint16_t *>(Display::FrameBuffer());
    constexpr uint16_t Magenta = 0xF81Fu;
    for (uint32_t i = 0; i < DisplayPixels; ++i) {
        const uint16_t v = pixels[i];
        const uint32_t r5 = (v >> 11) & 0x1Fu;
        const uint32_t g6 = (v >> 5) & 0x3Fu;
        const uint32_t b5 = v & 0x1Fu;
        const uint32_t r = (r5 << 3) | (r5 >> 2);
        const uint32_t g = (g6 << 2) | (g6 >> 4);
        const uint32_t b = (b5 << 3) | (b5 >> 2);
        const uint32_t luma = (77u * r + 150u * g + 29u * b) >> 8;
        if (luma >= 250u)
            pixels[i] = Magenta;
    }
}

void App::HandleDisplayGamma()
{
    if (hdrActive)
        return;
    const bool g = Ui::State().gammaEnable;
    if (g == displayGamma)
        return;
    displayGamma = g;
    if (g)
        display.isp().gamma().enable();
    else
        display.isp().gamma().disable();
}
