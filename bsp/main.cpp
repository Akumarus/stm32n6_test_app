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

/* Кадровые плоскости: 640x480 / HD — во внутренней AXISRAM,
   FullHD / 2K — во внешней PSRAM (XSPI1). */
static uint32_t frameW = 640;
static uint32_t frameH = 480;
static uint8_t *frameBase = (uint8_t *)0x34000000;
static uint32_t frameYSize = 640 * 480;
static uint32_t frameCSize = frameYSize / 4;
static uint32_t frameBytes = frameYSize + 2 * frameCSize;

static uint8_t *jpegOut = (uint8_t *)0x34152000;
static uint32_t JpegOutSize = 0x2E000u; /* 188 КБ, до 0x34180000 */
static bool psramReady = false;

static void SetVideoBuffers()
{
    frameBase = (uint8_t *)0x90000000;
    jpegOut = (uint8_t *)0x91000000;
    JpegOutSize = 2u * 1024u * 1024u;
}

static void SetFrameSize(uint32_t w, uint32_t h)
{
    frameW = w;
    frameH = h;
    frameYSize = w * h;
    frameCSize = frameYSize / 4;
    frameBytes = frameYSize + 2 * frameCSize;
}

static DCMIPP_FullPlanarDstAddressTypeDef Planes()
{
    uint8_t *y = frameBase;
    uint8_t *u = y + frameYSize;
    uint8_t *v = u + frameCSize;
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
    psramReady = psram.Init();
    SetVideoBuffers();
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

    if (!jpeg.Init(frameW, frameH, 82))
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
            SCB_InvalidateDCache_by_Addr((void *)frameBase, frameBytes);
            uint8_t *y = frameBase;
            uint8_t *u = y + frameYSize;
            uint8_t *v = u + frameCSize;
            uint32_t jpeg_len = jpeg.Encode(y, u, v, jpegOut, JpegOutSize);
            Csi::StartCapture(Planes());
            if (jpeg_len) {
                SCB_CleanDCache_by_Addr((void *)jpegOut, (jpeg_len + 31) & ~31u);
                protocol.StartJpegFrame(jpegOut, jpeg_len, uint16_t(frameW), uint16_t(frameH));
            }
        }

        if (protocol.IsSending())
            protocol.PollFrame();
    }
}