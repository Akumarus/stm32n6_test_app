#include "main.h"
#include "cdc.hpp"
#include "csi.hpp"
#include "display.hpp"
#include "gpio.h"
#include "hpdma.h"
#include "i2c.hpp"
#include "imx335.hpp"
#include "isp/isp.hpp"
#include "isp/stats/bpc_auto.hpp"
#include "isp/stats/blc_calibration.hpp"
#include "jpeg.hpp"
#include "protocol.hpp"
#include "psram.hpp"
#include "sccb.hpp"
#include "ui.hpp"
#include "video_format.hpp"

using IspPipe1 = Isp<&hdcmipp, DCMIPP_PIPE1>;
using IspPipe2 = Isp<&hdcmipp, DCMIPP_PIPE2>;

/* Разрешение */
static uint32_t width = 640;
static uint32_t height = 480;

/* Буфер кадра во внешней PSRAM.
   RGB565: 2 байта/пиксель; YUV420: Y + две хрома-плоскости. */
static uint8_t *rawImage = (uint8_t *)0x90000000;
static uint32_t rawImageYLen = width * height;
static uint32_t rawImageCLen = rawImageYLen / 4;

/* Стартовый адрес и размер jpg */
static uint8_t *jpgImage = (uint8_t *)0x91000000;
static uint32_t jpgImageLen = 4u * 1024u * 1024u;

static VideoFormat videoFormat = VideoFormat::Rgb565;

static void SetFrameSize(uint32_t w, uint32_t h)
{
    width = w;
    height = h;
    rawImageYLen = w * h;
    rawImageCLen = rawImageYLen / 4;
}

static uint32_t RawImageAddr() { return uint32_t(uintptr_t(rawImage)); }

/* DCMIPP YUV420_3 = YV12: в памяти сначала Y, затем V, затем U.
   HAL называет эти адреса UAddress/VAddress, поэтому порядок сохраняем
   как в рабочем YUV-варианте, а при кодировании меняем Cb/Cr местами. */
static DCMIPP_FullPlanarDstAddressTypeDef Planes()
{
    uint8_t *y = rawImage;
    uint8_t *v = y + rawImageYLen;
    uint8_t *u = v + rawImageCLen;
    return {uint32_t(uintptr_t(y)), uint32_t(uintptr_t(v)), uint32_t(uintptr_t(u))};
}

/* YUV-конверсия должна быть включена только для YUV420: в RGB565-режиме
   DCMIPP отдаёт RGB, и VENC сам делает RGB→YUV. */
static void ApplyVideoFormat(IspPipe1 &isp, VideoFormat format)
{
    if (format == VideoFormat::Rgb565) {
        isp.disableRgb2Yuv();
    } else {
        isp.configRgb2Yuv();
        isp.enableRgb2Yuv();
    }
}

/* Заполняет post-processing часть IspPipe1::Config:
   вход → crop → downsize → packer. */
static void FillModeConfig(IspPipe1::Config &cfg, uint32_t inW, uint32_t inH, uint32_t outW,
                           uint32_t outH, uint32_t cropStart, uint32_t cropSize, IspPipe1::Out fmt)
{
    cfg = {};
    cfg.wInp = uint16_t(inW);
    cfg.hInp = uint16_t(inH);
    cfg.wOut = outW;
    cfg.hOut = outH;
    cfg.fmt = fmt;

    cfg.cs.hStart = 0;
    cfg.cs.vStart = cropStart;
    cfg.cs.hSize = inW;
    cfg.cs.vSize = cropSize;

    cfg.ds.hInp = inW;
    cfg.ds.vInp = cropSize;
    cfg.ds.hOut = outW;
    cfg.ds.vOut = outH;
}

/* Общий путь настройки любого pipe через Isp-примитивы. */
template <class T>
static bool ApplyModeConfig(T &target, IspPipe1::Config &cfg, bool useCrop)
{
    if (!target.configFormat(&cfg))
        return false;

    if (useCrop) {
        if (!target.configCrop(&cfg) || !target.enableCrop())
            return false;
    } else {
        if (!target.disableCrop())
            return false;
    }

    if (!target.configDownsize(&cfg) || !target.enableDownsize())
        return false;

    return true;
}

/* pipe1: YUV-конверсия + формат/питч + crop + downsize. */
static bool ApplyIspVideoMode(IspPipe1 &isp, const OutputResolution &res, VideoFormat format)
{
    IspPipe1::Config cfg = {};
    FillModeConfig(cfg, res.sensorWidth, res.sensorHeight, res.width, res.height, res.cropStart,
                   res.cropHeight,
                   format == VideoFormat::Rgb565 ? IspPipe1::Out::Rgb565 : IspPipe1::Out::Yuv420);

    ApplyVideoFormat(isp, format);
    return ApplyModeConfig(isp, cfg, res.cropHeight != res.sensorHeight);
}

/* pipe2: RGB565 для LCD, вертикальный кроп под соотношение сторон. */
static bool ApplyPreviewMode(IspPipe2 &previewIsp, uint32_t outW, uint32_t outH, uint32_t inW,
                             uint32_t inH)
{
    if (outW == 0 || outH == 0 || inW == 0 || inH == 0)
        return false;

    uint32_t cropH = uint32_t((uint64_t(inW) * outH + outW / 2u) / outW);
    cropH = (cropH + 1u) & ~1u;
    if (cropH > inH)
        cropH = inH;
    const uint32_t cropStart = ((inH - cropH) / 2u) & ~1u;

    IspPipe1::Config cfg = {};
    FillModeConfig(cfg, inW, inH, outW, outH, cropStart, cropH, IspPipe1::Out::Rgb565);
    return ApplyModeConfig(previewIsp, cfg, cropH != inH);
}

static bool StartVideoCapture(Csi1 &csi, VideoFormat format)
{
    if (format == VideoFormat::Rgb565) {
        if (!csi.configAddress(RawImageAddr()))
            return false;
    } else {
        DCMIPP_FullPlanarDstAddressTypeDef planes = Planes();
        if (!csi.configAddress(&planes))
            return false;
    }
    return csi.enableCapture();
}

static bool StartVideoStream(Csi1 &csi, VideoFormat format)
{
    if (format == VideoFormat::Rgb565) {
        if (!csi.configAddress(RawImageAddr()))
            return false;
    } else {
        DCMIPP_FullPlanarDstAddressTypeDef planes = Planes();
        if (!csi.configAddress(&planes))
            return false;
    }
    return csi.enableStream();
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

static uint8_t sensorMode = 0;
static uint8_t bitDepth = 10;
static uint8_t outputMode = 0;

/* Применяет команды хоста к железу и накапливает смену режимов,
   пока идёт отправка кадра. */
class CameraCommandHandler : public ProtocolHandler {
  public:
    explicit CameraCommandHandler(Imx335 &cam, IspPipe1 &isp) : cam_(cam), isp_(isp) {}

    void OnExposure(uint32_t us) override { cam_.SetExposure(us); }

    void OnGain(uint32_t milliDb) override { cam_.SetGain(milliDb); }

    void OnExposureGain(uint32_t us, uint32_t milliDb) override
    {
        cam_.SetExposureGain(us, milliDb);
    }

    void OnWhiteBalance(uint32_t rMilli, uint32_t gMilli, uint32_t bMilli) override
    {
        wbRed_ = rMilli;
        wbGreen_ = gMilli;
        wbBlue_ = bMilli;
        ApplyExposureWhiteBalance();
    }

    void OnIspExposure(uint32_t milli) override
    {
        ispExposure_ = milli;
        ApplyExposureWhiteBalance();
    }

    void OnBlackLevel(uint32_t red, uint32_t green, uint32_t blue) override
    {
        IspPipe1::Config ispConfig = {};
        ispConfig.blackLevel.red = uint8_t(red);
        ispConfig.blackLevel.green = uint8_t(green);
        ispConfig.blackLevel.blue = uint8_t(blue);
        isp_.configBlackLevel(&ispConfig);
        isp_.enableBlackLevel();
    }

    void OnBlackLevelCalibrate() override { pendingBlcCalibration_ = true; }

    void OnContrastEnable(bool on) override
    {
        if (on)
            isp_.enableContrast();
        else
            isp_.disableContrast();
    }

    void OnContrastLut(const uint32_t *lum) override
    {
        if (lum == nullptr)
            return;
        IspPipe1::Config ispConfig = {};
        for (uint8_t i = 0; i < 9; ++i)
            ispConfig.contrast.lum[i] = uint8_t(lum[i] > 63u ? 63u : lum[i]);
        isp_.configContrast(&ispConfig);
    }

    void OnGammaEnable(bool on) override
    {
        if (on)
            isp_.enableGamma();
        else
            isp_.disableGamma();
    }

    void OnBadPixelEnable(bool on) override
    {
        if (on)
            isp_.enableBadPixel();
        else
            isp_.disableBadPixel();
    }

    void OnBadPixelStrength(uint32_t strength) override
    {
        BpcAuto<IspPipe1>::set(isp_, false);
        isp_.configBadPixel(strength);
    }

    void OnBadPixelAuto(bool on) override { BpcAuto<IspPipe1>::set(isp_, on); }

    void OnBadPixelStatus() override { pendingBprStatus_ = true; }

    bool TakeBadPixelStatus()
    {
        const bool pending = pendingBprStatus_;
        pendingBprStatus_ = false;
        return pending;
    }

    bool TakeBlackLevelCalibration()
    {
        const bool pending = pendingBlcCalibration_;
        pendingBlcCalibration_ = false;
        return pending;
    }

    void OnSensorMode(uint8_t mode) override { pendingSensorMode_ = mode; }

    void OnOutputMode(uint8_t mode) override { pendingOutputMode_ = mode; }

    void OnBitDepth(uint8_t bits) override { pendingBitDepth_ = bits; }

    void OnVideoFormat(uint8_t format) override
    {
        if (format <= 1)
            pendingVideoFormat_ = int(format);
    }

    bool HasPendingConfiguration() const
    {
        return pendingSensorMode_ >= 0 || pendingBitDepth_ >= 0 || pendingOutputMode_ >= 0 ||
               pendingVideoFormat_ >= 0;
    }

    void ApplyPendingConfiguration(uint8_t &sensorMode, uint8_t &bitDepth, uint8_t &outputMode,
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

  private:
    void ApplyExposureWhiteBalance()
    {
        IspPipe1::Config ispConfig = {};
        ispConfig.wb.red = wbRed_;
        ispConfig.wb.green = wbGreen_;
        ispConfig.wb.blue = wbBlue_;
        ispConfig.exposure = ispExposure_;
        isp_.configWhiteBalance(&ispConfig);
    }

    Imx335 &cam_;
    IspPipe1 &isp_;
    uint32_t wbRed_ = 1930;
    uint32_t wbGreen_ = 1000;
    uint32_t wbBlue_ = 1780;
    uint32_t ispExposure_ = 1000;
    int pendingSensorMode_ = -1;
    int pendingBitDepth_ = -1;
    int pendingOutputMode_ = -1;
    int pendingVideoFormat_ = -1;
    bool pendingBlcCalibration_ = false;
    bool pendingBprStatus_ = false;
};

extern "C" int main(void)
{
    HAL_Init();
    SCB_EnableICache();
    SCB_EnableDCache();
    MpuConfigPsramNonCacheable();
    SystemClock_Config();
    MX_GPIO_Init();

    static Psram psram;
    psram.Init();
    static I2c1 i2c;
    i2c.init();
    Cdc::Init();
    static Csi1 csi;
    csi.init();

    static IspPipe1 isp;
    static IspPipe2 previewIsp;
    IspPipe1::Config ispConfig{};
    ispConfig.inp = IspPipe1::Inp::Rggb;
    ispConfig.wb.red = 1930;
    ispConfig.wb.green = 1000;
    ispConfig.wb.blue = 1780;
    ispConfig.bits = 10;

    isp.configDemosaicing(&ispConfig);
    isp.enableDemosaicing();
    isp.configWhiteBalance(&ispConfig);
    isp.enableWhiteBalance();
    isp.configBlackLevel(&ispConfig);
    isp.enableBlackLevel();
    isp.configBadPixel(0);
    isp.enableBadPixel();
    BpcAuto<IspPipe1>::set(isp, false);

    /* Инициализация камеры imx335 */
    static Sccb<I2c1> sccb(i2c);
    static Imx335 imx335(sccb);
    imx335.Init();
    imx335.SetExposure(30000);
    imx335.SetStream(true);

    static CameraCommandHandler commands(imx335, isp);
    static Protocol protocol;

    static Jpeg jpeg;
    const OutputResolution bootRes = Protocol::ResolveOutput(0, 0);
    SetFrameSize(bootRes.width, bootRes.height);

    if (!ApplyIspVideoMode(isp, bootRes, videoFormat))
        Error_Handler();
    if (!jpeg.Init(width, height, 82, videoFormat))
        Error_Handler();

    SystemIsolation_Config();

    if (!Display::Init())
        Error_Handler();
    if (!Ui::Init())
        Error_Handler();

    if (!ApplyPreviewMode(previewIsp, Display::Width, Display::Height, bootRes.sensorWidth,
                          bootRes.sensorHeight))
        Error_Handler();
    if (!previewIsp.enablePipe2(uint32_t(uintptr_t(Display::FrameBuffer()))))
        Error_Handler();
    StartVideoCapture(csi, videoFormat);

    uint32_t encodedFrames = 0;

    while (1) {
        ux_system_tasks_run();

        static uint32_t fpsTick = HAL_GetTick();
        const uint32_t now = HAL_GetTick();
        if (now - fpsTick >= 1000u) {
            fpsTick = now;
            const uint32_t encodedFps = encodedFrames;
            encodedFrames = 0;
            Ui::Update(Csi1::TakePipe2Frames(), Csi1::TakePipe1Frames(), encodedFps);
        }

        static uint32_t bprTick = HAL_GetTick();
        if (now - bprTick >= 500u) {
            bprTick = now;
            BpcAuto<IspPipe1>::step(isp, imx335.GainMdb());
        }

        protocol.Poll(commands);

        if (commands.HasPendingConfiguration() && !protocol.IsSending()) {
            commands.ApplyPendingConfiguration(sensorMode, bitDepth, outputMode, videoFormat);

            OutputResolution res = Protocol::ResolveOutput(outputMode, sensorMode);

            // previewIsp.stopPreview();
            csi.disableStream();
            imx335.SetStream(false);
            imx335.SetMode(sensorMode, bitDepth);
            csi.configBitDepth(bitDepth);
            if (!ApplyIspVideoMode(isp, res, videoFormat))
                Error_Handler();
            SetFrameSize(res.width, res.height);
            if (!jpeg.Init(res.width, res.height, 82, videoFormat))
                Error_Handler();
            imx335.SetStream(true);
            StartVideoCapture(csi, videoFormat);
        }

        if (!protocol.IsSending() && commands.TakeBlackLevelCalibration()) {
            const OutputResolution raw = Protocol::ResolveOutput(outputMode, sensorMode);
            uint8_t r = 0;
            uint8_t g = 0;
            uint8_t b = 0;

            csi.disableStream();
            const bool started = StartVideoStream(csi, videoFormat);
            bool ok = false;
            if (started)
                ok = BlcCalibration<IspPipe1>::calibrate(isp, raw.sensorWidth, raw.sensorHeight,
                                                         bitDepth, &r, &g, &b);
            csi.disableStream();
            StartVideoCapture(csi, videoFormat);

            protocol.StartBlackLevelFrame(ok, r, g, b);
        }

        if (!protocol.IsSending() && commands.TakeBadPixelStatus()) {
            uint32_t bad = 0;
            (void)isp.readBadPixelCount(&bad);
            const uint8_t flags =
                uint8_t((isp.badPixelEnabled() ? 1u : 0u) |
                        (BpcAuto<IspPipe1>::isEnabled() ? 2u : 0u));
            protocol.StartBadPixelFrame(flags, uint8_t(isp.badPixelStrength()), uint16_t(bad));
        }

        if (Csi1::IsReady() && !protocol.IsSending()) {
            uint32_t len = 0;
            if (videoFormat == VideoFormat::Rgb565) {
                /* DCMIPP уже отдал RGB565, VENC сам делает RGB→YUV420. */
                len = jpeg.EncodeRgb(rawImage, jpgImage, jpgImageLen);
            } else {
                /* DCMIPP YUV420_3 = YV12 (Y, V, U), а VENC ждёт Cb=U, Cr=V. */
                uint8_t *y = rawImage;
                uint8_t *v = y + rawImageYLen;
                uint8_t *u = v + rawImageCLen;
                len = jpeg.Encode(y, u, v, jpgImage, jpgImageLen);
            }
            StartVideoCapture(csi, videoFormat);
            if (len) {
                ++encodedFrames;
                protocol.StartJpegFrame(jpgImage, len, uint16_t(width), uint16_t(height));
            }
        }

        if (protocol.IsSending())
            protocol.PollFrame();
    }
}