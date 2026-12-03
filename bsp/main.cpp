#include "main.h"
#include "cdc.hpp"
#include "csi.hpp"
#include "gpio.h"
#include "hpdma.h"
#include "i2c.hpp"
#include "imx335.hpp"
#include "jpeg.hpp"
#include "sccb.hpp"

/* Кадр 640x480 YUV 4:2:0, три плоскости подряд в AXISRAM1:
   Y (640*480), U (320*240), V (320*240) = 460800 байт.
   Проверьте, что линкер не использует 0x34000000..0x3407D000 */
#define FRAME_W 640
#define FRAME_H 480

static constexpr uint32_t Y_SIZE = FRAME_W * FRAME_H;
static constexpr uint32_t C_SIZE = Y_SIZE / 4;
static constexpr uint32_t FRAME_BYTES = Y_SIZE + 2 * C_SIZE; // 460800
static uint8_t *const plane_y = (uint8_t *)0x34000000;
static uint8_t *const plane_u = plane_y + Y_SIZE; // 0x3404B000, кратно 32
static uint8_t *const plane_v = plane_u + C_SIZE; // 0x3405DC00, кратно 32

static DCMIPP_FullPlanarDstAddressTypeDef Planes()
{
    return {(uint32_t)plane_y, (uint32_t)plane_u, (uint32_t)plane_v};
}

/* Команды от хоста (ASCII-строка, \n):
   E<мкс>         — экспозиция, например "E1500"
   G<мдБ>         — усиление сенсора, например "G3000" (3.0 дБ)
   W<r>,<g>,<b>   — баланс белого, усиления x1000, например "W1500,1000,1800" */
static void HandleCommand(Imx335 &cam, const char *line)
{
    char cmd = line[0];
    const char *p = line + 1;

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

extern "C" int main(void)
{
    HAL_Init();
    SCB_EnableICache();
    SCB_EnableDCache();
    SystemClock_Config();
    MX_GPIO_Init();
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

    Csi::StartCapture(Planes());

    static Jpeg jpeg;
    static uint8_t jpeg_out[100 * 1024] __attribute__((aligned(32)));
    if (!jpeg.Init(FRAME_W, FRAME_H, 82))
        Error_Handler();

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

        if (Csi::IsReady() && tx == IDLE) {
            /* DCMIPP писал плоскости в обход кэша — сбрасываем устаревшие строки */
            SCB_InvalidateDCache_by_Addr((void *)plane_y, FRAME_BYTES);
            jpeg_len = jpeg.Encode(plane_y, plane_u, plane_v, jpeg_out, sizeof(jpeg_out));
            Csi::StartCapture(Planes());
            if (jpeg_len) {
                hdr = {{'J', 'P', 'G', '1'}, FRAME_W, FRAME_H, jpeg_len, frame_id++};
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
            SCB_CleanDCache_by_Addr((void *)jpeg_out, (jpeg_len + 31) & ~31u);
            auto res = Cdc::write(jpeg_out, jpeg_len);
            switch (res) {
                case Cdc::Done:
                case Cdc::Error: tx = IDLE; break;
                default: break;
            }
        }
    }
}