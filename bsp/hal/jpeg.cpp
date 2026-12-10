#include "jpeg.hpp"
#include "stm32n6xx_hal.h"
#include "stm32n6xx_ll_venc.h"
#include "ewl.h"

/* VENC-аллокатор. Экземпляр кодека небольшой (~10 КБ), поэтому держим его
   во внутренней RAM: VENC обращается только к входным/выходным буферам,
   а служебные структуры читает CPU. */
alignas(16) static uint8_t ewlArena[64u * 1024u];
static uint32_t ewlUsed = 0;

static void EwlReset()
{
    ewlUsed = 0;
}

extern "C" void *EWLmalloc(u32 n)
{
    n = (n + 15u) & ~15u;
    if (n == 0)
        n = 16;
    if (ewlUsed + n > sizeof(ewlArena))
        return nullptr;

    void *p = ewlArena + ewlUsed;
    ewlUsed += n;
    return p;
}

extern "C" void EWLfree(void *p)
{
    (void)p;
}

Jpeg::~Jpeg()
{
    if (instance != nullptr) {
        (void)JpegEncRelease(instance);
        instance = nullptr;
    }
}

bool Jpeg::Init(uint32_t w, uint32_t h, uint32_t quality, VideoFormat fmt)
{
    if (w == 0 || h == 0 || (w & 15u) != 0 || (h & 1u) != 0)
        return false;

    if (instance != nullptr) {
        (void)JpegEncRelease(instance);
        instance = nullptr;
    }
    EwlReset();

    width = w;
    height = h;
    format = fmt;
    lastError = 0;

    /* VENC должен быть доступен как secure/privileged до первого обращения. */
    __HAL_RCC_RIFSC_CLK_ENABLE();
    RIMC_MasterConfig_t master = {};
    master.MasterCID = RIF_CID_1;
    master.SecPriv = RIF_ATTRIBUTE_SEC | RIF_ATTRIBUTE_PRIV;
    HAL_RIF_RIMC_ConfigMasterAttributes(RIF_MASTER_INDEX_VENC, &master);
    HAL_RIF_RISC_SetSlaveSecureAttributes(RIF_RISC_PERIPH_INDEX_VENC,
                                          RIF_ATTRIBUTE_SEC | RIF_ATTRIBUTE_PRIV);

    /* VENCRAM должен принадлежать VENC, а не системе. */
    __HAL_RCC_SYSCFG_CLK_ENABLE();
    SYSCFG->VENCRAMCR &= ~1u;

    LL_VENC_Init();

    cfg = {};
    cfg.inputWidth = w;
    cfg.inputHeight = h;
    cfg.codingWidth = w;
    cfg.codingHeight = h;
    cfg.frameType = (format == VideoFormat::Rgb565) ? JPEGENC_RGB565
                                                     : JPEGENC_YUV420_PLANAR;
    cfg.codingType = JPEGENC_WHOLE_FRAME;
    cfg.codingMode = JPEGENC_420_MODE;
    cfg.rotation = JPEGENC_ROTATE_0;
    cfg.unitsType = JPEGENC_DOTS_PER_INCH;
    cfg.markerType = JPEGENC_SINGLE_MARKER;
    cfg.xDensity = 72;
    cfg.yDensity = 72;
    cfg.restartInterval = 0;
    cfg.colorConversion.type = JPEGENC_RGBTOYUV_BT601;
    cfg.qLevel = (quality * 10u + 50u) / 100u;
    if (cfg.qLevel > 10u)
        cfg.qLevel = 10u;

    JpegEncRet ret = JpegEncInit(&cfg, &instance);
    if (ret != JPEGENC_OK) {
        lastError = uint32_t(ret);
        instance = nullptr;
        return false;
    }

    ret = JpegEncSetPictureSize(instance, &cfg);
    if (ret != JPEGENC_OK) {
        lastError = uint32_t(ret);
        (void)JpegEncRelease(instance);
        instance = nullptr;
        return false;
    }

    return true;
}

uint32_t Jpeg::Encode(const uint8_t *y, const uint8_t *cb, const uint8_t *cr, uint8_t *dst,
                      uint32_t outSize)
{
    if (instance == nullptr || format != VideoFormat::Yuv420 || y == nullptr || cb == nullptr ||
        cr == nullptr || dst == nullptr || outSize < 1024u) {
        lastError = ~0u;
        return 0;
    }

    /* VENC пишет в PSRAM в обход D-кэша — буферы сделаны некэшируемыми в MPU. */
    in = {};
    in.frameHeader = 1;
    in.busLum = size_t(uintptr_t(y));
    in.busCb = size_t(uintptr_t(cb));
    in.busCr = size_t(uintptr_t(cr));
    in.pLum = y;
    in.pCb = cb;
    in.pCr = cr;
    in.pOutBuf = dst;
    in.busOutBuf = size_t(uintptr_t(dst));
    in.outBufSize = outSize;

    JpegEncRet ret;
    do {
        ret = JpegEncEncode(instance, &in, &outInfo, nullptr, nullptr);
    } while (ret == JPEGENC_RESTART_INTERVAL);

    if (ret != JPEGENC_FRAME_READY || outInfo.jfifSize == 0) {
        lastError = uint32_t(ret);
        return 0;
    }

    lastError = 0;
    return outInfo.jfifSize;
}

uint32_t Jpeg::EncodeRgb(const uint8_t *rgb, uint8_t *dst, uint32_t outSize)
{
    if (instance == nullptr || format != VideoFormat::Rgb565 || rgb == nullptr || dst == nullptr ||
        outSize < 1024u) {
        lastError = ~0u;
        return 0;
    }

    in = {};
    in.frameHeader = 1;
    in.busLum = size_t(uintptr_t(rgb));
    in.busCb = size_t(uintptr_t(rgb));
    in.busCr = size_t(uintptr_t(rgb));
    in.pLum = rgb;
    in.pCb = rgb;
    in.pCr = rgb;
    in.pOutBuf = dst;
    in.busOutBuf = size_t(uintptr_t(dst));
    in.outBufSize = outSize;

    JpegEncRet ret;
    do {
        ret = JpegEncEncode(instance, &in, &outInfo, nullptr, nullptr);
    } while (ret == JPEGENC_RESTART_INTERVAL);

    if (ret != JPEGENC_FRAME_READY || outInfo.jfifSize == 0) {
        lastError = uint32_t(ret);
        return 0;
    }

    lastError = 0;
    return outInfo.jfifSize;
}
