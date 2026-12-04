#include "main.h"
#include "cdc.hpp"
#include "csi.hpp"
#include "gpio.h"
#include "hpdma.h"
#include "i2c.hpp"
#include "imx335.hpp"
#include "jpeg.hpp"
#include "psram.hpp"
#include "sccb.hpp"
#include "xspi.h"

/* PSRAM (XSPI1) должна быть non-cacheable: в неё пишут DCMIPP и JPEG-DMA,
   а читает CPU/USB. Иначе кэш даёт розовый оттенок и артефакты. */
static void MPU_ConfigPsram()
{
    MPU_Attributes_InitTypeDef attr = {0};
    MPU_Region_InitTypeDef region = {0};

    HAL_MPU_Disable();

    attr.Number = MPU_ATTRIBUTES_NUMBER0;
    attr.Attributes = INNER_OUTER(MPU_NOT_CACHEABLE);
    HAL_MPU_ConfigMemoryAttributes(&attr);

    region.Enable = MPU_REGION_ENABLE;
    region.Number = MPU_REGION_NUMBER0;
    region.AttributesIndex = MPU_ATTRIBUTES_NUMBER0;
    region.BaseAddress = 0x90000000u;
    region.LimitAddress = 0x92000000u - 1u;
    region.AccessPermission = MPU_REGION_ALL_RW;
    region.DisableExec = MPU_INSTRUCTION_ACCESS_DISABLE;
    region.IsShareable = MPU_ACCESS_NOT_SHAREABLE;
    HAL_MPU_ConfigRegion(&region);

    HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);
}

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

static void SetVideoBuffers(bool external)
{
    if (external) {
        /* FullHD/2K: кадр и JPEG — во внешней PSRAM */
        frameBase = (uint8_t *)0x90000000;
        jpegOut = (uint8_t *)0x91000000;
        JpegOutSize = 2u * 1024u * 1024u;
    } else {
        frameBase = (uint8_t *)0x34000000;
        jpegOut = (uint8_t *)0x34152000;
        JpegOutSize = 0x2E000u;
    }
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

/* Команды от хоста (ASCII-строка, \n):
   E<мкс>         — экспозиция, например "E1500"
   G<мдБ>         — усиление сенсора, например "G3000" (3.0 дБ)
   W<r>,<g>,<b>   — баланс белого, усиления x1000, например "W1500,1000,1800"
   M<0|1>         — сенсор: 0 = 2592x1944, 1 = 1312x972 (2x2 binning)
   O<0|1>         — выход pipe1: 0 = 640x480, 1 = HD 1280x720
   D<10|12>       — битность сенсора */
static int pendingSensorMode = -1;
static int pendingBitDepth = -1;
static int pendingOutputMode = -1;
static uint8_t sensorMode = 0;
static uint8_t bitDepth = 10;
static uint8_t outputMode = 0;

static void HandleCommand(Imx335 &cam, const char *line)
{
    char cmd = line[0];
    const char *p = line + 1;

    if (cmd == 'O' || cmd == 'o' || cmd == 'D' || cmd == 'd') {
        while (*p == ' ' || *p == '=')
            p++;
        uint32_t v = 0;
        bool has_digits = false;
        for (; *p >= '0' && *p <= '9'; p++) {
            v = v * 10 + uint32_t(*p - '0');
            has_digits = true;
        }
        if (!has_digits)
            return;
        if (cmd == 'O' || cmd == 'o')
            pendingOutputMode = (v <= 3) ? int(v) : 0;
        else
            pendingBitDepth = (v == 12) ? 12 : 10;
        return;
    }

    if (cmd == 'M' || cmd == 'm') {
        while (*p == ' ' || *p == '=')
            p++;
        if (*p >= '0' && *p <= '9')
            pendingSensorMode = (*p == '1') ? 1 : 0;
        return;
    }

    if (cmd == 'W' || cmd == 'w') {
        uint32_t v[3] = {0, 0, 0};
        for (int i = 0; i < 3; i++) {
            while (*p == ' ' || *p == ',' || *p == '=')
                p++;
            if (*p < '0' || *p > '9')
                return;
            while (*p >= '0' && *p <= '9')
                v[i] = v[i] * 10 + uint32_t(*p++ - '0');
        }
        Csi::SetWhiteBalance(v[0], v[1], v[2]);
        return;
    }

    if (cmd != 'E' && cmd != 'e' && cmd != 'G' && cmd != 'g')
        return;
    while (*p == ' ' || *p == '=')
        p++;
    uint32_t value = 0;
    bool has_digits = false;
    for (; *p >= '0' && *p <= '9'; p++) {
        value = value * 10 + uint32_t(*p - '0');
        has_digits = true;
    }
    if (!has_digits)
        return;
    if (cmd == 'E' || cmd == 'e')
        cam.SetExposure(value);
    else
        cam.SetGain(value);
}

constexpr uint32_t PsramBase = 0x90000000u;
constexpr size_t PsramSize = 32u * 1024u * 1024u;

// 1. Шина данных: бегущая единица и ноль по одному адресу
static bool TestDataBus(volatile uint32_t *addr)
{
    for (uint32_t bit = 1; bit != 0; bit <<= 1) {
        *addr = bit;
        if (*addr != bit)
            return false;
        *addr = ~bit;
        if (*addr != ~bit)
            return false;
    }
    return true;
}

// 2. Шина адреса: в ячейки со степенями двойки пишем свой адрес
static bool TestAddressBus(volatile uint32_t *base, size_t bytes)
{
    size_t words = bytes / sizeof(uint32_t);

    for (size_t off = 1; off < words; off <<= 1)
        base[off] = static_cast<uint32_t>(off);
    base[0] = 0xAAAAAAAAu;

    for (size_t off = 1; off < words; off <<= 1)
        if (base[off] != static_cast<uint32_t>(off))
            return false;
    return true;
}

// 3. Полное заполнение и проверка паттерном (уникальное значение для каждого слова)
static bool TestFill(volatile uint32_t *base, size_t bytes, uint32_t seed)
{
    size_t words = bytes / sizeof(uint32_t);

    for (size_t i = 0; i < words; i++)
        base[i] = static_cast<uint32_t>(i) * 2654435761u ^ seed;

    for (size_t i = 0; i < words; i++)
        if (base[i] != (static_cast<uint32_t>(i) * 2654435761u ^ seed))
            return false;
    return true;
}

bool psramOk = false;

bool SelfTest(void)
{
    auto *mem = reinterpret_cast<volatile uint32_t *>(PsramBase);

    if (!TestDataBus(mem))
        return false;
    if (!TestAddressBus(mem, PsramSize))
        return false;
    if (!TestFill(mem, 1024 * 1024, 0x12345678u))
        return false; // сначала 1 МБ
    // потом можно всю память: TestFill(mem, PsramSize, 0xA5A5A5A5u)
    return true;
}

extern "C" int main(void)
{
    HAL_Init();
    MPU_ConfigPsram();
    SCB_EnableICache();
    SCB_EnableDCache();
    SystemClock_Config();
    MX_GPIO_Init();

    static Psram psram;
    psramReady = psram.Init();
    if (SelfTest()) {
        psramOk = true;
    }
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

    static Jpeg jpeg;
    SetFrameSize(640, 480);
    if (!jpeg.Init(frameW, frameH, 82))
        Error_Handler();

    Csi::StartCapture(Planes());

    SystemIsolation_Config();

    /* Протокол по USB CDC: заголовок 16 байт + JPEG (little-endian)
       magic 'JPG1' (4) | width u16 | height u16 | size u32 | frame_id u32 */
    struct __attribute__((packed)) FrameHdr
    {
        char magic[4];
        uint16_t w, h;
        uint32_t size;
        uint32_t id;
    };
    static FrameHdr hdr;
    uint32_t frame_id = 0;
    uint32_t jpeg_len = 0;
    enum { IDLE, SEND_HDR, SEND_DATA } tx = IDLE;

    /* Приём команд по CDC (обратное направление, не мешает отправке кадров). */
    static uint8_t cmd_rx[64];
    static char cmd_line[32];
    uint32_t cmd_len = 0;

    while (1) {
        ux_system_tasks_run();

        uint32_t got = 0;
        if (Cdc::read(cmd_rx, sizeof(cmd_rx), &got) == Cdc::Done) {
            for (uint32_t i = 0; i < got; i++) {
                char c = char(cmd_rx[i]);
                if (c == '\r' || c == '\n') {
                    if (cmd_len) {
                        cmd_line[cmd_len] = '\0';
                        HandleCommand(imx335, cmd_line);
                        cmd_len = 0;
                    }
                } else if (cmd_len < sizeof(cmd_line) - 1) {
                    cmd_line[cmd_len++] = c;
                } else {
                    cmd_len = 0; /* строка слишком длинная — сбрасываем */
                }
            }
        }

        if ((pendingSensorMode >= 0 || pendingBitDepth >= 0 || pendingOutputMode >= 0) &&
            tx == IDLE) {
            if (pendingSensorMode >= 0)
                sensorMode = uint8_t(pendingSensorMode);
            if (pendingBitDepth >= 0)
                bitDepth = uint8_t(pendingBitDepth);
            if (pendingOutputMode >= 0)
                outputMode = uint8_t(pendingOutputMode);
            pendingSensorMode = pendingBitDepth = pendingOutputMode = -1;

            uint32_t inW = sensorMode ? 1312 : 2592;
            uint32_t inH = sensorMode ? 972 : 1944;

            uint32_t outW = 640, outH = 480;
            switch (outputMode) {
                case 3:
                    outW = 2560;
                    outH = 1440;
                    break;
                case 2:
                    outW = 1920;
                    outH = 1080;
                    break;
                case 1:
                    outW = 1280;
                    outH = 720;
                    break;
                default:
                    outW = 640;
                    outH = 480;
                    break;
            }

            /* binning не умеет апскейлить: максимум HD */
            if (sensorMode && outputMode > 1) {
                outputMode = 1;
                outW = 1280;
                outH = 720;
            }
            /* без PSRAM FullHD/2K недоступны */
            if (outputMode >= 2 && !psramReady) {
                outputMode = 1;
                outW = 1280;
                outH = 720;
            }

            bool external = (outputMode >= 2);
            uint32_t cropV = outputMode ? (sensorMode ? 738 : 1458) : inH;
            uint32_t cropStart = ((inH - cropV) / 2) & ~1u;

            Csi::StopStream();
            imx335.SetStream(false);
            imx335.SetMode(sensorMode, bitDepth);
            Csi::SetBitDepth(bitDepth);
            Csi::SetVideoMode(outW, outH, inW, inH, cropStart, cropV);
            SetVideoBuffers(external);
            SetFrameSize(outW, outH);
            if (!jpeg.Init(outW, outH, 82))
                Error_Handler();
            imx335.SetStream(true);
            Csi::StartCapture(Planes());
        }

        if (Csi::IsReady() && tx == IDLE) {
            /* DCMIPP писал плоскости в обход кэша — сбрасываем устаревшие строки */
            SCB_InvalidateDCache_by_Addr((void *)frameBase, frameBytes);
            uint8_t *y = frameBase;
            uint8_t *u = y + frameYSize;
            uint8_t *v = u + frameCSize;
            jpeg_len = jpeg.Encode(y, u, v, jpegOut, JpegOutSize);
            Csi::StartCapture(Planes());
            if (jpeg_len) {
                hdr = {
                    {'J', 'P', 'G', '1'}, uint16_t(frameW), uint16_t(frameH), jpeg_len, frame_id++};
                tx = SEND_HDR;
            }
        }

        if (tx == SEND_HDR) {
            auto res = Cdc::write(reinterpret_cast<uint8_t *>(&hdr), sizeof(hdr));
            switch (res) {
                case Cdc::Status::Done: tx = SEND_DATA; break;
                case Cdc::Status::Error: tx = IDLE; break;
                default: break;
            }
        } else if (tx == SEND_DATA) {
            SCB_CleanDCache_by_Addr((void *)jpegOut, (jpeg_len + 31) & ~31u);
            auto res = Cdc::write(jpegOut, jpeg_len);
            switch (res) {
                case Cdc::Done:
                case Cdc::Error: tx = IDLE; break;
                default: break;
            }
        }
    }
}