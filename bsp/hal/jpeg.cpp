#include "jpeg.hpp"
#include "stm32n6xx_hal.h"
#include "stm32n6xx_hal_def.h"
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
    if ((w % 16) || (h % 16) || w > MaxWidth || w == 0 || h == 0)
        return false;

    width = w;
    height = h;
    rowBytes = (w / 16) * 384;
    rows = h / 16;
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

/* Возвращает фактический размер JPEG или 0 при ошибке. */
uint32_t Jpeg::Encode(const uint16_t *inp, uint8_t *out, uint32_t outSize)
{
    if (!inp || !out || rows == 0 || outSize < 16) {
        lastError = 0xFFFFFFFFu;
        return 0;
    }

    src = inp;
    row = 0;
    g_outLen = 0;
    g_outCap = outSize;
    g_overflow = false;
    g_done = false;
    g_halErr = hjpeg.ErrorCode = HAL_JPEG_ERROR_NONE;

    ConvertRow(0);
    uint32_t startTime = HAL_GetTick();
    HAL_StatusTypeDef st = HAL_JPEG_Encode(&hjpeg, chunk, rowBytes, out, outSize, HAL_MAX_DELAY);
    if (st == HAL_OK) {
        uint32_t t0 = HAL_GetTick();
        while (!g_done && !g_halErr && !g_overflow && (HAL_GetTick() - t0) < 5000) {
            ux_system_tasks_run();
        }
        if (!g_done)
            st = HAL_TIMEOUT;
    }
    uint32_t finishTime = HAL_GetTick();
    uint32_t time = finishTime - startTime;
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
        ConvertRow(row);
        HAL_JPEG_ConfigInputBuffer(&hjpeg, chunk, rowBytes);
    } else {
        HAL_JPEG_ConfigInputBuffer(&hjpeg, chunk, 0); // данных больше нет
    }
}

void Jpeg::rgb565ToRgb(uint16_t v, int &r, int &g, int &b)
{
    r = (v >> 11) & 0x1F;
    r = (r << 3) | (r >> 2);
    g = (v >> 5) & 0x3F;
    g = (g << 2) | (g >> 4);
    b = v & 0x1F;
    b = (b << 3) | (b >> 2);
}

/* Одна строка MCU 16xN: RGB565 -> YCbCr 4:2:0 (Y00 Y01 Y10 Y11 Cb Cr, 384 байта на MCU) */
void Jpeg::ConvertRow(uint32_t rowIdx)
{
    const uint32_t my = rowIdx * 16;
    uint8_t *dst = chunk;
    for (uint32_t mx = 0; mx < width; mx += 16, dst += 384) {
        uint8_t *Cb = dst + 256, *Cr = dst + 320;
        for (uint32_t by = 0; by < 16; by += 2) {
            const uint16_t *p0 = src + (my + by) * width + mx;
            const uint16_t *p1 = p0 + width;
            for (uint32_t bx = 0; bx < 16; bx += 2) {
                uint8_t *y0 = dst + ((by >> 3) * 2 + (bx >> 3)) * 64 + (by & 7) * 8 + (bx & 7);
                int sr = 0, sg = 0, sb = 0;
                const uint16_t px[4] = {p0[bx], p0[bx + 1], p1[bx], p1[bx + 1]};
                for (int k = 0; k < 4; k++) {
                    int r = (px[k] >> 11) & 0x1F;
                    r = (r << 3) | (r >> 2);
                    int g = (px[k] >> 5) & 0x3F;
                    g = (g << 2) | (g >> 4);
                    int b = px[k] & 0x1F;
                    b = (b << 3) | (b >> 2);
                    y0[(k >> 1) * 8 + (k & 1)] = (77 * r + 150 * g + 29 * b) >> 8;
                    sr += r;
                    sg += g;
                    sb += b;
                }
                const uint32_t ci = (by >> 1) * 8 + (bx >> 1);
                Cb[ci] = ((-43 * sr - 85 * sg + 128 * sb) >> 10) + 128;
                Cr[ci] = ((128 * sr - 107 * sg - 21 * sb) >> 10) + 128;
            }
        }
    }
}
