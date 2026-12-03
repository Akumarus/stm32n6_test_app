#include "jpeg.hpp"
#include "stm32n6xx_hal.h"
#include "stm32n6xx_hal_def.h"
#include <cstring>
extern "C" {
#include "ux_api.h"
}
static Jpeg *g_self = nullptr;
static uint32_t g_outLen = 0; // сколько байт JPEG уже принято
static uint32_t g_outCap = 0; // размер выходного буфера
static volatile bool g_overflow = false;
static volatile uint32_t g_halErr = 0;

extern "C" void HAL_JPEG_GetDataCallback(JPEG_HandleTypeDef *h, uint32_t n)
{
    (void)h;
    (void)n;
    if (g_self)
        g_self->NextChunk();
}

static volatile bool g_done = false;

extern "C" void HAL_JPEG_EncodeCpltCallback(JPEG_HandleTypeDef *h)
{
    (void)h;
    g_done = true;
}

/* HAL вызывает этот колбэк, когда выходной буфер заполнен или кодирование
   завершено. Суммируем фактическую длину JPEG. */
extern "C" void HAL_JPEG_DataReadyCallback(JPEG_HandleTypeDef *h, uint8_t *p, uint32_t len)
{
    (void)h;
    (void)p;
    if (g_outLen + len > g_outCap) {
        g_overflow = true; // кадр не влез в буфер — потом отбросим
    } else {
        g_outLen += len;
    }
}

extern "C" void HAL_JPEG_ErrorCallback(JPEG_HandleTypeDef *h) { g_halErr = h->ErrorCode; }

bool Jpeg::Init(uint32_t w, uint32_t h, uint32_t q)
{
    if ((w % 16) || w > MaxWidth || w == 0 || h == 0)
        return false;

    width = w;
    height = h;
    rowBytes = (w / 16) * 384;
    rows = (h + 15) / 16;
    g_self = this;
    lastError = 0;

    conf.ColorSpace = JPEG_YCBCR_COLORSPACE;
    conf.ChromaSubsampling = JPEG_420_SUBSAMPLING;
    conf.ImageWidth = w;
    conf.ImageHeight = h;
    conf.ImageQuality = q;

    hjpeg.Instance = JPEG;
    if (HAL_JPEG_Init(&hjpeg) != HAL_OK)
        return false;
    if (HAL_JPEG_ConfigEncoding(&hjpeg, &conf) != HAL_OK)
        return false;
    return true;
}

/* y, cb, cr — плоскости YUV 4:2:0: Y width*height, Cb и Cr по (width/2)*(height/2).
   Возвращает фактический размер JPEG или 0 при ошибке. */
uint32_t Jpeg::Encode(const uint8_t *y, const uint8_t *cb, const uint8_t *cr, uint8_t *out,
                      uint32_t outSize)
{
    if (!y || !cb || !cr || !out || rows == 0 || outSize < 16) {
        lastError = 0xFFFFFFFFu;
        return 0;
    }

    Y = y;
    Cb = cb;
    Cr = cr;
    row = 0;
    g_outLen = 0;
    g_outCap = outSize;
    g_overflow = false;
    g_done = false;
    g_halErr = hjpeg.ErrorCode = HAL_JPEG_ERROR_NONE;

    PackRow(0);

    HAL_StatusTypeDef st = HAL_JPEG_Encode(&hjpeg, chunk, rowBytes, out, outSize, HAL_MAX_DELAY);
    if (st == HAL_OK) {
        uint32_t t0 = HAL_GetTick();
        while (!g_done && !g_halErr && !g_overflow && (HAL_GetTick() - t0) < 5000) {
            ux_system_tasks_run();
        }
        if (!g_done)
            st = HAL_TIMEOUT;
    }

    lastError = hjpeg.ErrorCode;

    if (st != HAL_OK || g_overflow || g_halErr != 0 || hjpeg.ErrorCode != HAL_JPEG_ERROR_NONE) {
        if (!lastError)
            lastError = (st == HAL_TIMEOUT) ? HAL_JPEG_ERROR_TIMEOUT : 0xFFFFFFFFu;
        Recover();
        return 0;
    }
    return g_outLen;
}

/* После ошибки/таймаута периферия остаётся в BUSY/ERROR, поэтому переинициализируем её. */
void Jpeg::Recover()
{
    HAL_JPEG_Abort(&hjpeg);
    hjpeg.ErrorCode = HAL_JPEG_ERROR_NONE;
    hjpeg.State = HAL_JPEG_STATE_READY;
    if (HAL_JPEG_Init(&hjpeg) == HAL_OK) {
        (void)HAL_JPEG_ConfigEncoding(&hjpeg, &conf);
    }
}

void Jpeg::NextChunk()
{
    row++;
    if (row < rows) {
        PackRow(row);
        HAL_JPEG_ConfigInputBuffer(&hjpeg, chunk, rowBytes);
    } else {
        HAL_JPEG_ConfigInputBuffer(&hjpeg, chunk, 0); // данных больше нет
    }
}

/* Одна строка MCU (16 строк пикселей): раскладка плоскостей Y/Cb/Cr в порядок MCU
   для JPEG-кодека, 384 байта на MCU 16x16 в 4:2:0:
   Y00(64) Y01(64) Y10(64) Y11(64) Cb(64) Cr(64), каждый блок 8x8 построчно.
   Чистое копирование, без арифметики. pitch плоскостей = width (Y) и width/2 (Cb, Cr). */
void Jpeg::PackRow(uint32_t r)
{
    const uint32_t my = r * 16;
    const uint32_t cw = width / 2;
    const uint32_t ch = height / 2;
    uint8_t *dst = chunk;
    for (uint32_t mx = 0; mx < width; mx += 16, dst += 384) {
        for (uint32_t b = 0; b < 4; b++) {
            uint8_t *d = dst + b * 64;
            for (int i = 0; i < 8; i++) {
                uint32_t yrow = my + (b >> 1) * 8 + i;
                if (yrow >= height)
                    yrow = height - 1; /* неполный нижний MCU — дублируем строку */
                const uint8_t *s = Y + yrow * width + mx + (b & 1) * 8;
                memcpy(d + i * 8, s, 8);
            }
        }
        for (int i = 0; i < 8; i++) {
            uint32_t crow = my / 2 + i;
            if (crow >= ch)
                crow = (ch > 0) ? ch - 1 : 0;
            const uint8_t *su = Cb + crow * cw + mx / 2;
            const uint8_t *sv = Cr + crow * cw + mx / 2;
            memcpy(dst + 256 + i * 8, su, 8);
            memcpy(dst + 320 + i * 8, sv, 8);
        }
    }
}