#include "main.h"
#include "camera_command_handler.hpp"
#include "cdc.hpp"
#include "csi.hpp"
#include "display.hpp"
#include "gpio.h"
#include "isp/pipe1.hpp"
#include "isp/pipe2.hpp"
#include "isp/stats/blc_calibration.hpp"
#include "isp/stats/bpc_auto.hpp"
#include "jpeg.hpp"
#include "macro.hpp"
#include "protocol.hpp"
#include "psram.hpp"
#include "ui.hpp"
#include "video/cam.hpp"
#include "video/video.hpp"

static OutputResolution PreviewResolution(const OutputResolution &in)
{
    OutputResolution res = in;
    res.width = Display::Width;
    res.height = Display::Height;

    uint32_t cropH = uint32_t((uint64_t(in.sensorWidth) * res.height + res.width / 2u) / res.width);
    cropH = (cropH + 1u) & ~1u;
    if (cropH > in.sensorHeight)
        cropH = in.sensorHeight;
    res.cropHeight = cropH;
    res.cropStart = ((in.sensorHeight - cropH) / 2u) & ~1u;
    return res;
}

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
    Cdc::Init();

    static Video<Pipe1<&hdcmipp>> cameraVideo;
    static Cam camera(cameraVideo);
    static Video<Pipe2<&hdcmipp>> display;
    BpcAuto<Pipe1<&hdcmipp>>::set(camera.isp(), false);

    static CameraCommandHandler commands(camera);
    static Protocol protocol;

    static Jpeg jpeg;
    const OutputResolution bootRes = Protocol::ResolveOutput(0, 0);

    CHECK(camera.init(bootRes, videoFormat));
    CHECK(jpeg.Init(camera.width(), camera.height(), 82, videoFormat));

    SystemIsolation_Config();

    Display::Init();
    Ui::Init();

    const OutputResolution displayRes = PreviewResolution(bootRes);
    CHECK(display.init(displayRes, VideoFormat::Rgb565, uint32_t(uintptr_t(Display::FrameBuffer()))));
    CHECK(Csi1::enablePipe2(display.rawImageAddr()));
    camera.startCapture();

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
            BpcAuto<Pipe1<&hdcmipp>>::step(camera.isp(), camera.gainMdb());
        }

        protocol.Poll(commands);

        if (commands.HasPendingConfiguration() && !protocol.IsSending()) {
            commands.ApplyPendingConfiguration(sensorMode, bitDepth, outputMode, videoFormat);

            OutputResolution res = Protocol::ResolveOutput(outputMode, sensorMode);
            camera.stop();
            camera.setMode(sensorMode, bitDepth);
            camera.configBitDepth(bitDepth);
            camera.configure(res, videoFormat);
            jpeg.Init(camera.width(), camera.height(), 82, videoFormat);
            camera.startCapture();
        }

        if (!protocol.IsSending() && commands.TakeBlackLevelCalibration()) {
            const OutputResolution raw = Protocol::ResolveOutput(outputMode, sensorMode);
            uint8_t r = 0;
            uint8_t g = 0;
            uint8_t b = 0;

            camera.stop();
            const bool started = camera.startStream();
            bool ok = false;
            if (started)
                ok = BlcCalibration<Pipe1<&hdcmipp>>::calibrate(camera.isp(), raw.sensorWidth,
                                                                raw.sensorHeight, bitDepth, &r, &g, &b);
            if (ok)
                camera.config().blackLevel = IspTypes::BlackLevel(r, g, b);
            camera.stop();
            camera.startCapture();

            protocol.StartBlackLevelFrame(ok, r, g, b);
        }

        if (!protocol.IsSending() && commands.TakeBadPixelStatus()) {
            uint32_t bad = 0;
            auto &pipe = camera.isp();
            (void)pipe.bpc().readCount(&bad);
            const uint8_t flags = uint8_t((pipe.bpc().isEnabled() ? 1u : 0u) |
                                          (BpcAuto<Pipe1<&hdcmipp>>::isEnabled() ? 2u : 0u));
            protocol.StartBadPixelFrame(flags, uint8_t(pipe.bpc().strength()), uint16_t(bad));
        }

        if (Csi1::IsReady() && !protocol.IsSending()) {
            uint32_t len = 0;
            if (videoFormat == VideoFormat::Rgb565) {
                /* DCMIPP уже отдал RGB565, VENC сам делает RGB→YUV420. */
                len = jpeg.EncodeRgb(camera.frameBuffer(), jpgImage, jpgImageLen);
            } else {
                /* DCMIPP YUV420_3 = YV12 (Y, V, U), а VENC ждёт Cb=U, Cr=V. */
                uint8_t *y = camera.frameBuffer();
                uint8_t *v = y + camera.rawImageYLen();
                uint8_t *u = v + camera.rawImageCLen();
                len = jpeg.Encode(y, u, v, jpgImage, jpgImageLen);
            }
            camera.startCapture();
            if (len) {
                ++encodedFrames;
                protocol.StartJpegFrame(jpgImage, len, uint16_t(camera.width()),
                                        uint16_t(camera.height()));
            }
        }

        if (protocol.IsSending())
            protocol.PollFrame();
    }
}
