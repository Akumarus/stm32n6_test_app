#include "main.h"
#include "cam/cam.hpp"
#include "camera_command_handler.hpp"
#include "cdc.hpp"
#include "csi.hpp"
#include "display.hpp"
#include "gpio.h"
#include "hpdma.h"
#include "isp/pipe2.hpp"
#include "isp/pipe3.hpp"
#include "isp/stats/blc_calibration.hpp"
#include "isp/stats/bpc_auto.hpp"
#include "jpeg.hpp"
#include "protocol.hpp"
#include "psram.hpp"
#include "ui.hpp"

/* Стартовый адрес и размер jpg */
static uint8_t *jpgImage = (uint8_t *)0x91000000;
static uint32_t jpgImageLen = 4u * 1024u * 1024u;

static VideoFormat videoFormat = VideoFormat::Rgb565;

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
    static Cam cam;
    cam.init();
    Cdc::Init();

    static Pipe2<&hdcmipp> isp;
    static Pipe3<&hdcmipp> previewIsp;
    Pipe2<&hdcmipp>::Config ispConfig{};
    ispConfig.inp = Pipe2<&hdcmipp>::Inp::Rggb;
    ispConfig.wb.red = 1930;
    ispConfig.wb.green = 1000;
    ispConfig.wb.blue = 1780;
    ispConfig.bits = 10;

    BpcAuto<Pipe2<&hdcmipp>>::set(isp, false);

    cam.setExposure(30000);

    static CameraCommandHandler commands(cam, isp, ispConfig);
    static Protocol protocol;

    static Jpeg jpeg;
    const OutputResolution bootRes = Protocol::ResolveOutput(0, 0);

    if (!cam.configureVideoMode(bootRes, videoFormat, ispConfig) || !isp.config(ispConfig) ||
        !isp.enable())
        Error_Handler();
    if (!jpeg.Init(cam.width(), cam.height(), 82, videoFormat))
        Error_Handler();

    SystemIsolation_Config();

    Display::Init();
    Ui::Init();

    Pipe3<&hdcmipp>::Config previewConfig{};
    if (!cam.configurePreviewMode(Display::Width, Display::Height, bootRes.sensorWidth,
                                  bootRes.sensorHeight, previewConfig) ||
        !previewIsp.config(previewConfig) || !previewIsp.enable())
        Error_Handler();
    if (!previewIsp.enablePipe2(uint32_t(uintptr_t(Display::FrameBuffer()))))
        Error_Handler();
    cam.startCapture();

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
            BpcAuto<Pipe2<&hdcmipp>>::step(isp, cam.gainMdb());
        }

        protocol.Poll(commands);

        if (commands.HasPendingConfiguration() && !protocol.IsSending()) {
            commands.ApplyPendingConfiguration(sensorMode, bitDepth, outputMode, videoFormat);

            OutputResolution res = Protocol::ResolveOutput(outputMode, sensorMode);

            // previewIsp.stopPreview();
            cam.stop();
            cam.setMode(sensorMode, bitDepth);
            cam.configBitDepth(bitDepth);
            if (!cam.configureVideoMode(res, videoFormat, ispConfig) || !isp.config(ispConfig) ||
                !isp.enable())
                Error_Handler();
            if (!jpeg.Init(cam.width(), cam.height(), 82, videoFormat))
                Error_Handler();
            cam.startCapture();
        }

        if (!protocol.IsSending() && commands.TakeBlackLevelCalibration()) {
            const OutputResolution raw = Protocol::ResolveOutput(outputMode, sensorMode);
            uint8_t r = 0;
            uint8_t g = 0;
            uint8_t b = 0;

            cam.stop();
            const bool started = cam.startStream();
            bool ok = false;
            if (started)
                ok = BlcCalibration<Pipe2<&hdcmipp>>::calibrate(
                    isp, raw.sensorWidth, raw.sensorHeight, bitDepth, &r, &g, &b);
            if (ok) {
                ispConfig.blackLevel.red = r;
                ispConfig.blackLevel.green = g;
                ispConfig.blackLevel.blue = b;
            }
            cam.stop();
            cam.startCapture();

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
                len = jpeg.EncodeRgb(cam.frameBuffer(), jpgImage, jpgImageLen);
            } else {
                /* DCMIPP YUV420_3 = YV12 (Y, V, U), а VENC ждёт Cb=U, Cr=V. */
                uint8_t *y = cam.frameBuffer();
                uint8_t *v = y + cam.rawImageYLen();
                uint8_t *u = v + cam.rawImageCLen();
                len = jpeg.Encode(y, u, v, jpgImage, jpgImageLen);
            }
            cam.startCapture();
            if (len) {
                ++encodedFrames;
                protocol.StartJpegFrame(jpgImage, len, uint16_t(cam.width()),
                                        uint16_t(cam.height()));
            }
        }

        if (protocol.IsSending())
            protocol.PollFrame();
    }
}