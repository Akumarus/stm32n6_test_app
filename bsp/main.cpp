#include "main.h"
#include "cdc.hpp"
#include "csi.hpp"
#include "gpio.h"
#include "hpdma.h"
#include "i2c.hpp"
#include "imx335.hpp"
#include "jpeg.hpp"
#include "protocol.hpp"
#include "psram.hpp"
#include "sccb.hpp"
#include "xspi.h"

/* Разрешение */
static uint32_t width = 640;
static uint32_t height = 480;

/* Буферы YUV 4:2:0 во внешней PSRAM  */
static uint8_t *rawImage = (uint8_t *)0x90000000;
static uint32_t rawImageYLen = width * height;
static uint32_t rawImageCLen = rawImageYLen / 4;
static uint32_t rawImageBytes = rawImageYLen + 2 * rawImageCLen;

/* Стартовый адрес и размер jpg */
static uint8_t *jpgImage = (uint8_t *)0x91000000;
static uint32_t jpgImageLen = 2u * 1024u * 1024u;

static void SetFrameSize(uint32_t w, uint32_t h)
{
    width = w;
    height = h;
    rawImageYLen = w * h;
    rawImageCLen = rawImageYLen / 4;
    rawImageBytes = rawImageYLen + 2 * rawImageCLen;
}

static DCMIPP_FullPlanarDstAddressTypeDef Planes()
{
    uint8_t *y = rawImage;
    uint8_t *u = y + rawImageYLen;
    uint8_t *v = u + rawImageCLen;
    return {(uint32_t)y, (uint32_t)u, (uint32_t)v};
}

static uint8_t sensorMode = 0;
static uint8_t bitDepth = 10;
static uint8_t outputMode = 0;

/* Применяет команды хоста к железу и накапливает смену режимов,
   пока идёт отправка кадра. */
class CameraCommandHandler : public ProtocolHandler {
  public:
    explicit CameraCommandHandler(Imx335 &cam) : cam_(cam) {}

    void OnExposure(uint32_t us) override { cam_.SetExposure(us); }

    void OnGain(uint32_t milliDb) override { cam_.SetGain(milliDb); }

    void OnExposureGain(uint32_t us, uint32_t milliDb) override
    {
        cam_.SetExposureGain(us, milliDb);
    }

    void OnWhiteBalance(uint32_t rMilli, uint32_t gMilli, uint32_t bMilli) override
    {
        Csi::SetWhiteBalance(rMilli, gMilli, bMilli);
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
    int pendingSensorMode_ = -1;
    int pendingBitDepth_ = -1;
    int pendingOutputMode_ = -1;
};

extern "C" int main(void)
{
    HAL_Init();
    SCB_EnableICache();
    SCB_EnableDCache();
    SystemClock_Config();
    MX_GPIO_Init();

    static Psram psram;
    psram.Init();
    MX_HPDMA1_Init();
    Cdc::Init();
    Csi::Init();
    I2c1::Init();

    /* Инициализация камеры imx335 */
    static Sccb<I2c1> sccb;
    static Imx335 imx335(sccb);
    imx335.Init();
    imx335.SetExposure(30000);
    imx335.SetStream(true);

    static CameraCommandHandler commands(imx335);
    static Protocol protocol;

    static Jpeg jpeg;
    SetFrameSize(640, 480);

    if (!jpeg.Init(width, height, 82))
        Error_Handler();

    Csi::StartCapture(Planes());

    SystemIsolation_Config();

    while (1) {
        ux_system_tasks_run();

        protocol.Poll(commands);

        if (commands.HasPendingConfiguration() && !protocol.IsSending()) {
            commands.ApplyPendingConfiguration(sensorMode, bitDepth, outputMode);

            OutputResolution res = Protocol::ResolveOutput(outputMode, sensorMode);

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

        if (Csi::IsReady() && !protocol.IsSending()) {
            /* DCMIPP писал плоскости в обход кэша — сбрасываем устаревшие строки */
            SCB_InvalidateDCache_by_Addr((void *)rawImage, rawImageBytes);
            uint8_t *y = rawImage;
            uint8_t *u = y + rawImageYLen;
            uint8_t *v = u + rawImageCLen;
            uint32_t len = jpeg.Encode(y, u, v, jpgImage, jpgImageLen);
            Csi::StartCapture(Planes());
            if (len) {
                SCB_CleanDCache_by_Addr((void *)jpgImage, (len + 31) & ~31u);
                protocol.StartJpegFrame(jpgImage, len, uint16_t(width), uint16_t(height));
            }
        }

        if (protocol.IsSending())
            protocol.PollFrame();
    }
}