#include "main.h"
#include "cdc.hpp"
#include "csi.hpp"
#include "display.hpp"
#include "gpio.h"
#include "hpdma.h"
#include "i2c.hpp"
#include "imx335.hpp"
#include "isp.hpp"
#include "jpeg.hpp"
#include "protocol.hpp"
#include "psram.hpp"
#include "sccb.hpp"
#include "ui.hpp"

/* Разрешение */
static uint32_t width = 640;
static uint32_t height = 480;

/* Буферы YUV 4:2:0 во внешней PSRAM  */
static uint8_t *rawImage = (uint8_t *)0x90000000;
static uint32_t rawImageYLen = width * height;
static uint32_t rawImageCLen = rawImageYLen / 4;

/* Стартовый адрес и размер jpg */
static uint8_t *jpgImage = (uint8_t *)0x91000000;
static uint32_t jpgImageLen = 4u * 1024u * 1024u;

static void SetFrameSize(uint32_t w, uint32_t h)
{
    width = w;
    height = h;
    rawImageYLen = w * h;
    rawImageCLen = rawImageYLen / 4;
}

static DCMIPP_FullPlanarDstAddressTypeDef Planes()
{
    uint8_t *y = rawImage;
    uint8_t *u = y + rawImageYLen;
    uint8_t *v = u + rawImageCLen;
    return {(uint32_t)y, (uint32_t)u, (uint32_t)v};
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
    explicit CameraCommandHandler(Imx335 &cam, Isp &isp) : cam_(cam), isp_(isp) {}

    void OnExposure(uint32_t us) override { cam_.SetExposure(us); }

    void OnGain(uint32_t milliDb) override { cam_.SetGain(milliDb); }

    void OnExposureGain(uint32_t us, uint32_t milliDb) override
    {
        cam_.SetExposureGain(us, milliDb);
    }

    void OnWhiteBalance(uint32_t rMilli, uint32_t gMilli, uint32_t bMilli) override
    {
        // Csi::SetWhiteBalance(rMilli, gMilli, bMilli);
        Isp::Config ispConfig = {};
        ispConfig.wb.red = rMilli;
        ispConfig.wb.green = gMilli;
        ispConfig.wb.blue = bMilli;
        isp_.configWhiteBalance(&ispConfig);
    }

    void OnBlackLevel(uint32_t red, uint32_t green, uint32_t blue) override
    {
        Isp::Config ispConfig = {};
        ispConfig.blackLevel.red = uint8_t(red);
        ispConfig.blackLevel.green = uint8_t(green);
        ispConfig.blackLevel.blue = uint8_t(blue);
        isp_.configBlackLevel(&ispConfig);
        isp_.enableBlackLevel();
    }

    void OnBlackLevelCalibrate() override { pendingBlcCalibration_ = true; }

    void OnBadPixelEnable(bool on) override
    {
        if (on)
            isp_.enableBadPixelRemoval();
        else
            isp_.disableBadPixelRemoval();
    }

    void OnBadPixelStrength(uint32_t strength) override
    {
        isp_.setBadPixelAuto(false);
        isp_.configBadPixelRemoval(strength);
    }

    void OnBadPixelAuto(bool on) override { isp_.setBadPixelAuto(on); }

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

    bool HasPendingConfiguration() const
    {
        return pendingSensorMode_ >= 0 || pendingBitDepth_ >= 0 || pendingOutputMode_ >= 0;
    }

    void ApplyPendingConfiguration(uint8_t &sensorMode, uint8_t &bitDepth, uint8_t &outputMode)
    {
        if (pendingSensorMode_ >= 0)
            sensorMode = uint8_t(pendingSensorMode_);
        if (pendingBitDepth_ >= 0)
            bitDepth = uint8_t(pendingBitDepth_);
        if (pendingOutputMode_ >= 0)
            outputMode = uint8_t(pendingOutputMode_);
        pendingSensorMode_ = pendingBitDepth_ = pendingOutputMode_ = -1;
    }

  private:
    Imx335 &cam_;
    Isp &isp_;
    int pendingSensorMode_ = -1;
    int pendingBitDepth_ = -1;
    int pendingOutputMode_ = -1;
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
    I2c1::Init();
    Cdc::Init();
    Csi::Init();

    static Isp isp(DCMIPP, DCMIPP_PIPE1);
    Isp::Config ispConfig{};
    ispConfig.width = 1920;
    ispConfig.height = 1080;
    ispConfig.inp = Isp::Inp::Rggb;
    ispConfig.out = Isp::Out::Yuv420;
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
    isp.configBadPixelRemoval(0);
    isp.enableBadPixelRemoval();
    isp.setBadPixelAuto(true);
    isp.configRgb2Yuv();
    isp.enableRgb2Yuv();

    /* Инициализация камеры imx335 */
    static Sccb<I2c1> sccb;
    static Imx335 imx335(sccb);
    imx335.Init();
    imx335.SetExposure(30000);
    imx335.SetStream(true);

    static CameraCommandHandler commands(imx335, isp);
    static Protocol protocol;

    static Jpeg jpeg;
    SetFrameSize(640, 480);

    if (!jpeg.Init(width, height, 82))
        Error_Handler();

    SystemIsolation_Config();

    if (!Display::Init())
        Error_Handler();
    if (!Ui::Init())
        Error_Handler();

    if (!Csi::StartPreview(uint32_t(uintptr_t(Display::FrameBuffer())), Display::Width,
                           Display::Height, 2592, 1944))
        Error_Handler();
    Csi::StartCapture(Planes());

    uint32_t encodedFrames = 0;

    while (1) {
        ux_system_tasks_run();

        static uint32_t fpsTick = HAL_GetTick();
        const uint32_t now = HAL_GetTick();
        if (now - fpsTick >= 1000u) {
            fpsTick = now;
            const uint32_t encodedFps = encodedFrames;
            encodedFrames = 0;
            Ui::Update(Csi::TakePreviewFrames(), Csi::TakeSensorFrames(), encodedFps);
        }

        static uint32_t bprTick = HAL_GetTick();
        if (now - bprTick >= 500u) {
            bprTick = now;
            isp.badPixelAutoStep(imx335.GainMdb());
        }

        protocol.Poll(commands);

        if (commands.HasPendingConfiguration() && !protocol.IsSending()) {
            commands.ApplyPendingConfiguration(sensorMode, bitDepth, outputMode);

            OutputResolution res = Protocol::ResolveOutput(outputMode, sensorMode);

            // Csi::StopPreview();
            Csi::StopStream();
            imx335.SetStream(false);
            imx335.SetMode(sensorMode, bitDepth);
            Csi::SetBitDepth(bitDepth);
            Csi::SetVideoMode(res.width, res.height, res.sensorWidth, res.sensorHeight,
                              res.cropStart, res.cropHeight);
            SetFrameSize(res.width, res.height);
            if (!jpeg.Init(res.width, res.height, 82))
                Error_Handler();
            imx335.SetStream(true);
            Csi::StartCapture(Planes());
        }

        if (!protocol.IsSending() && commands.TakeBlackLevelCalibration()) {
            const OutputResolution raw = Protocol::ResolveOutput(outputMode, sensorMode);
            uint8_t r = 0;
            uint8_t g = 0;
            uint8_t b = 0;

            Csi::StopStream();
            const bool started = Csi::StartCaptureContinuous(Planes());
            bool ok = false;
            if (started)
                ok = isp.calibrateBlackLevel(raw.sensorWidth, raw.sensorHeight, bitDepth, &r, &g,
                                             &b);
            Csi::StopStream();
            Csi::StartCapture(Planes());

            protocol.StartBlackLevelFrame(ok, r, g, b);
        }

        if (!protocol.IsSending() && commands.TakeBadPixelStatus()) {
            uint32_t bad = 0;
            (void)isp.readBadPixelCount(&bad);
            const uint8_t flags = uint8_t((isp.badPixelEnabled() ? 1u : 0u) |
                                          (isp.badPixelAuto() ? 2u : 0u));
            protocol.StartBadPixelFrame(flags, uint8_t(isp.badPixelStrength()), uint16_t(bad));
        }

        if (Csi::IsReady() && !protocol.IsSending()) {
            uint8_t *y = rawImage;
            uint8_t *plane1 = y + rawImageYLen;
            uint8_t *plane2 = plane1 + rawImageCLen;

            /* DCMIPP YUV420_3 = YV12 (Y, V, U), а VENC ждёт Cb=U, Cr=V. */
            uint32_t len = jpeg.Encode(y, plane2, plane1, jpgImage, jpgImageLen);
            Csi::StartCapture(Planes());
            if (len) {
                ++encodedFrames;
                protocol.StartJpegFrame(jpgImage, len, uint16_t(width), uint16_t(height));
            }
        }

        if (protocol.IsSending())
            protocol.PollFrame();
    }
}