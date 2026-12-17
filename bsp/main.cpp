#include "main.h"
#include "cdc.hpp"
#include "csi.hpp"
#include "display.hpp"
#include "gpio.h"
#include "hpdma.h"
#include "i2c.hpp"
#include "imx335.hpp"
#include "isp/pipe2.hpp"
#include "isp/pipe3.hpp"
#include "isp/stats/blc_calibration.hpp"
#include "isp/stats/bpc_auto.hpp"
#include "jpeg.hpp"
#include "protocol.hpp"
#include "psram.hpp"
#include "sccb.hpp"
#include "ui.hpp"
#include "video_format.hpp"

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

static uint32_t RawImageAddr()
{
    return uint32_t(uintptr_t(rawImage));
}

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

/* Заполняет часть Config, отвечающую за вход, crop, downsize и packer. */
static void FillModeConfig(Pipe2<&hdcmipp>::Config &cfg, uint32_t inW, uint32_t inH,
                           uint32_t outW, uint32_t outH, uint32_t cropStart, uint32_t cropSize,
                           Pipe2<&hdcmipp>::Out fmt)
{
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

/* pipe1: конфигурация и включение всех слоёв Pipe2. */
static bool ApplyIspVideoMode(Pipe2<&hdcmipp> &isp, Pipe2<&hdcmipp>::Config &cfg,
                              const OutputResolution &res, VideoFormat format)
{
    FillModeConfig(cfg, res.sensorWidth, res.sensorHeight, res.width, res.height, res.cropStart,
                   res.cropHeight,
                   format == VideoFormat::Rgb565 ? Pipe2<&hdcmipp>::Out::Rgb565
                                                 : Pipe2<&hdcmipp>::Out::Yuv420);

    return isp.config(cfg) && isp.enable();
}

/* pipe2: RGB565 для LCD, вертикальный кроп под соотношение сторон. */
static bool ApplyPreviewMode(Pipe3<&hdcmipp> &previewIsp, uint32_t outW, uint32_t outH,
                             uint32_t inW, uint32_t inH)
{
    if (outW == 0 || outH == 0 || inW == 0 || inH == 0)
        return false;

    uint32_t cropH = uint32_t((uint64_t(inW) * outH + outW / 2u) / outW);
    cropH = (cropH + 1u) & ~1u;
    if (cropH > inH)
        cropH = inH;
    const uint32_t cropStart = ((inH - cropH) / 2u) & ~1u;

    Pipe2<&hdcmipp>::Config cfg = {};
    FillModeConfig(cfg, inW, inH, outW, outH, cropStart, cropH, Pipe2<&hdcmipp>::Out::Rgb565);
    return previewIsp.config(cfg) && previewIsp.enable();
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
    explicit CameraCommandHandler(Imx335 &cam, Pipe2<&hdcmipp> &isp,
                                  Pipe2<&hdcmipp>::Config &ispConfig)
        : cam_(cam), isp_(isp), ispConfig_(ispConfig)
    {
    }

    void OnExposure(uint32_t us) override { cam_.SetExposure(us); }

    void OnGain(uint32_t milliDb) override { cam_.SetGain(milliDb); }

    void OnExposureGain(uint32_t us, uint32_t milliDb) override
    {
        cam_.SetExposureGain(us, milliDb);
    }

    void OnWhiteBalance(uint32_t rMilli, uint32_t gMilli, uint32_t bMilli) override
    {
        ispConfig_.wb.red = rMilli;
        ispConfig_.wb.green = gMilli;
        ispConfig_.wb.blue = bMilli;
        isp_.wb().config(&ispConfig_.wb, ispConfig_.exposure);
    }

    void OnIspExposure(uint32_t milli) override
    {
        ispConfig_.exposure = milli;
        isp_.wb().config(&ispConfig_.wb, ispConfig_.exposure);
    }

    void OnBlackLevel(uint32_t red, uint32_t green, uint32_t blue) override
    {
        ispConfig_.blackLevel.red = uint8_t(red);
        ispConfig_.blackLevel.green = uint8_t(green);
        ispConfig_.blackLevel.blue = uint8_t(blue);
        isp_.blc().config(&ispConfig_.blackLevel);
        isp_.blc().enable();
    }

    void OnBlackLevelCalibrate() override { pendingBlcCalibration_ = true; }

    void OnContrastEnable(bool on) override
    {
        ispConfig_.contrastEnabled = on;
        if (on)
            isp_.contrast().enable();
        else
            isp_.contrast().disable();
    }

    void OnContrastLut(const uint32_t *lum) override
    {
        if (lum == nullptr)
            return;
        for (uint8_t i = 0; i < 9; ++i)
            ispConfig_.contrast.lum[i] = uint8_t(lum[i] > 63u ? 63u : lum[i]);
        isp_.contrast().config(&ispConfig_.contrast);
    }

    void OnGammaEnable(bool on) override
    {
        ispConfig_.gammaEnabled = on;
        if (on)
            isp_.gamma().enable();
        else
            isp_.gamma().disable();
    }

    void OnBadPixelEnable(bool on) override
    {
        ispConfig_.badPixel.enabled = on;
        if (on)
            isp_.bpc().enable();
        else
            isp_.bpc().disable();
    }

    void OnBadPixelStrength(uint32_t strength) override
    {
        ispConfig_.badPixel.strength = uint8_t(strength > 255u ? 255u : strength);
        BpcAuto<Pipe2<&hdcmipp>>::set(isp_, false);
        isp_.bpc().config(strength);
    }

    void OnBadPixelAuto(bool on) override { BpcAuto<Pipe2<&hdcmipp>>::set(isp_, on); }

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
    Imx335 &cam_;
    Pipe2<&hdcmipp> &isp_;
    Pipe2<&hdcmipp>::Config &ispConfig_;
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

    static Pipe2<&hdcmipp> isp;
    static Pipe3<&hdcmipp> previewIsp;
    Pipe2<&hdcmipp>::Config ispConfig{};
    ispConfig.inp = Pipe2<&hdcmipp>::Inp::Rggb;
    ispConfig.wb.red = 1930;
    ispConfig.wb.green = 1000;
    ispConfig.wb.blue = 1780;
    ispConfig.bits = 10;

    if (!isp.config(ispConfig) || !isp.enable())
        Error_Handler();
    BpcAuto<Pipe2<&hdcmipp>>::set(isp, false);

    /* Инициализация камеры imx335 */
    static Sccb<I2c1> sccb(i2c);
    static Imx335 imx335(sccb);
    imx335.Init();
    imx335.SetExposure(30000);
    imx335.SetStream(true);

    static CameraCommandHandler commands(imx335, isp, ispConfig);
    static Protocol protocol;

    static Jpeg jpeg;
    const OutputResolution bootRes = Protocol::ResolveOutput(0, 0);
    SetFrameSize(bootRes.width, bootRes.height);

    if (!ApplyIspVideoMode(isp, ispConfig, bootRes, videoFormat))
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
            BpcAuto<Pipe2<&hdcmipp>>::step(isp, imx335.GainMdb());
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
            if (!ApplyIspVideoMode(isp, ispConfig, res, videoFormat))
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
                ok = BlcCalibration<Pipe2<&hdcmipp>>::calibrate(
                    isp, raw.sensorWidth, raw.sensorHeight, bitDepth, &r, &g, &b);
            if (ok) {
                ispConfig.blackLevel.red = r;
                ispConfig.blackLevel.green = g;
                ispConfig.blackLevel.blue = b;
            }
            csi.disableStream();
            StartVideoCapture(csi, videoFormat);

            protocol.StartBlackLevelFrame(ok, r, g, b);
        }

        if (!protocol.IsSending() && commands.TakeBadPixelStatus()) {
            uint32_t bad = 0;
            (void)isp.bpc().readCount(&bad);
            const uint8_t flags = uint8_t((isp.bpc().isEnabled() ? 1u : 0u) |
                                          (BpcAuto<Pipe2<&hdcmipp>>::isEnabled() ? 2u : 0u));
            protocol.StartBadPixelFrame(flags, uint8_t(isp.bpc().strength()), uint16_t(bad));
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