#include "app.hpp"
#include "csi.hpp"
#include "display.hpp"
#include "gpio.h"
#include "isp/stats/blc_calibration.hpp"
#include "isp/stats/bpc_auto.hpp"
#include "macro.hpp"
#include "main.h"
#include "psram.hpp"
#include "stm32n6xx_hal_dma2d.h"
#include "touch.hpp"
#include "ui.hpp"
#include <cmath>
#include <cstring>

namespace {

constexpr uint32_t DisplayPixels = Display::Width * Display::Height;
constexpr uint32_t HdrStripLines = 16u;
constexpr uint32_t HdrStripPixels = Display::Width * HdrStripLines;

/* Строки HDR обрабатываются через DMA2D во внутренней RAM: CPU не читает
   внешнюю PSRAM по одному пикселю (некэшируемая память очень медленная). */
struct alignas(32) HdrStripBuffers
{
    uint16_t a[HdrStripPixels];
    uint16_t b[HdrStripPixels];
    uint16_t out[HdrStripPixels];
};

static_assert((HdrStripPixels * sizeof(uint16_t)) % 32u == 0u,
              "HDR strip must be aligned to cache line");

HdrStripBuffers hdrStrips;
DMA2D_HandleTypeDef hdrDma2d;
bool hdrDmaReady = false;

constexpr uint32_t HdrBlock = 16u;
constexpr uint32_t HdrBlocksX = Display::Width / HdrBlock;
constexpr uint32_t HdrBlocksY = Display::Height / HdrBlock;
static_assert(Display::Width % HdrBlock == 0u && Display::Height % HdrBlock == 0u,
              "HDR block map requires divisible size");
constexpr uint32_t HdrScaleLutSize = 2048u;
constexpr uint32_t HdrLinearMax = 8160u; /* до 32x */

uint16_t hdrBaseMap[HdrBlocksX * HdrBlocksY];
uint16_t hdrNextBaseMap[HdrBlocksX * HdrBlocksY];
uint16_t hdrScaleLut[HdrScaleLutSize];
uint16_t hdrShortWeightLut[256];
bool hdrTablesReady = false;

void InitHdrTables()
{
    if (hdrTablesReady)
        return;
    for (uint32_t i = 0; i < HdrScaleLutSize; ++i) {
        const uint32_t b = i * 4u;
        const uint32_t denom = b + 127u;
        uint32_t q = (255u * 256u + denom / 2u) / denom;
        if (q < 1u)
            q = 1u;
        if (q > 2048u)
            q = 2048u;
        hdrScaleLut[i] = uint16_t(q);
    }
    for (uint32_t l = 0; l < 256u; ++l) {
        uint32_t w;
        if (l <= 195u)
            w = 0u;
        else if (l >= 240u)
            w = 256u;
        else
            w = (l - 195u) * 256u / 45u;
        hdrShortWeightLut[l] = uint16_t(w);
    }
    hdrTablesReady = true;
}

void ResetHdrBaseMap()
{
    for (uint32_t i = 0; i < HdrBlocksX * HdrBlocksY; ++i)
        hdrBaseMap[i] = 128u;
    for (uint32_t i = 0; i < HdrBlocksX * HdrBlocksY; ++i)
        hdrNextBaseMap[i] = 128u;
}

struct HdrLinearParams
{
    uint16_t shortR[32] = {};
    uint16_t shortG[64] = {};
    uint16_t shortB[32] = {};
};

void BuildHdrLinearParams(uint32_t longUs, uint32_t shortUs, HdrLinearParams &p)
{
    InitHdrTables();
    uint32_t ratioQ = 256u;
    if (longUs > 0u && shortUs > 0u)
        ratioQ = uint32_t((uint64_t(longUs) << 8u) / shortUs);
    CLAMP_VALUE(ratioQ, 256u, HdrLinearMax / 255u * 256u);
    for (uint32_t i = 0; i < 32u; ++i) {
        const uint32_t v8 = (i << 3) | (i >> 2);
        uint32_t q = uint32_t((v8 * ratioQ + 128u) >> 8u);
        if (q > HdrLinearMax)
            q = HdrLinearMax;
        p.shortR[i] = uint16_t(q);
        p.shortB[i] = uint16_t(q);
    }
    for (uint32_t i = 0; i < 64u; ++i) {
        const uint32_t v8 = (i << 2) | (i >> 4);
        uint32_t q = uint32_t((v8 * ratioQ + 128u) >> 8u);
        if (q > HdrLinearMax)
            q = HdrLinearMax;
        p.shortG[i] = uint16_t(q);
    }
}

/* Константы авто-экспозиции/авто-WB (как в camera.py). */
constexpr float AeTarget = 108.0f;
constexpr float AeDeadband = 8.0f;
constexpr uint32_t AeIntervalMs = 250;
constexpr float AeEmaAlpha = 0.35f;
constexpr float AeMaxStep = 1.6f;
constexpr float AeHighlightMax = 250.0f;
constexpr float AeMinMean = 90.0f;
constexpr uint32_t SettleMs = 160;
constexpr uint32_t AwbIntervalMs = 400;
constexpr float AwbAlpha = 0.4f;

constexpr uint32_t ExpMinUs = 10;
constexpr uint32_t ExpMaxUs = 33000;
constexpr uint32_t GainMaxCode = 100;

struct PreviewStats
{
    float mean = 0.0f;
    float p99 = 0.0f;
    uint32_t maskCount = 0;
    float mr = 0.0f;
    float mg = 0.0f;
    float mb = 0.0f;
};

uint32_t ClampExposure(uint32_t us)
{
    if (us < ExpMinUs)
        return ExpMinUs;
    if (us > ExpMaxUs)
        return ExpMaxUs;
    return us;
}

uint32_t FlickerStep()
{
    switch (Ui::State().flickerIndex) {
        case 1: return 10000;
        case 2: return 8333;
        default: return 0;
    }
}

uint32_t SnapExposure(uint32_t us, uint32_t step)
{
    us = ClampExposure(us);
    if (step == 0)
        return us;
    uint32_t k = (us + step / 2u) / step;
    while (k > 0 && k * step > ExpMaxUs)
        --k;
    if (k == 0)
        return step;
    return k * step;
}

void SamplePreview(PreviewStats &s)
{
    const uint16_t *pixels = reinterpret_cast<const uint16_t *>(Display::FrameBuffer());
    uint32_t hist[256] = {};
    uint64_t sum = 0;
    uint64_t sumR = 0;
    uint64_t sumG = 0;
    uint64_t sumB = 0;
    uint32_t n = 0;
    uint32_t mask = 0;

    for (uint32_t y = 0; y < Display::Height; y += 4) {
        const uint16_t *row = pixels + y * Display::Width;
        for (uint32_t x = 0; x < Display::Width; x += 4) {
            const uint16_t v = row[x];
            const uint32_t r5 = (v >> 11) & 0x1Fu;
            const uint32_t g6 = (v >> 5) & 0x3Fu;
            const uint32_t b5 = v & 0x1Fu;
            const uint32_t r = (r5 << 3) | (r5 >> 2);
            const uint32_t g = (g6 << 2) | (g6 >> 4);
            const uint32_t b = (b5 << 3) | (b5 >> 2);
            const uint32_t luma = (77u * r + 150u * g + 29u * b) >> 8;
            hist[luma]++;
            sum += luma;
            ++n;
            if (luma > 20u && luma < 235u) {
                sumR += r;
                sumG += g;
                sumB += b;
                ++mask;
            }
        }
    }

    if (n == 0)
        return;
    s.mean = float(sum) / float(n);
    const uint32_t target = uint32_t((uint64_t(n) * 999u) / 1000u);
    uint32_t acc = 0;
    uint32_t p = 255;
    for (uint32_t i = 0; i < 256; ++i) {
        acc += hist[i];
        if (acc >= target) {
            p = i;
            break;
        }
    }
    s.p99 = float(p);
    s.maskCount = mask;
    if (mask > 0) {
        s.mr = float(sumR) / float(mask);
        s.mg = float(sumG) / float(mask);
        s.mb = float(sumB) / float(mask);
    }
}

float ClampF(float v, float lo, float hi)
{
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

__attribute__((always_inline)) inline uint32_t Rgb565Luma(uint16_t v)
{
    const uint32_t r5 = (v >> 11) & 31u;
    const uint32_t g6 = (v >> 5) & 63u;
    const uint32_t b5 = v & 31u;
    const uint32_t r = (r5 << 3) | (r5 >> 2);
    const uint32_t g = (g6 << 2) | (g6 >> 4);
    const uint32_t b = (b5 << 3) | (b5 >> 2);
    return (77u * r + 150u * g + 29u * b) >> 8;
}

__attribute__((optimize("O2"))) bool DetermineHdrSwap(const uint16_t *a16, const uint16_t *b16)
{
    uint32_t sumA = 0;
    uint32_t sumB = 0;
    const uint32_t step = (DisplayPixels / 512u) | 1u;
    for (uint32_t i = 0; i < DisplayPixels; i += step) {
        sumA += Rgb565Luma(a16[i]);
        sumB += Rgb565Luma(b16[i]);
    }
    return sumB > sumA;
}

/* Линейное HDR-слияние: короткий кадр приводится к шкале длинного по
   отношению экспозиций, затем локальный tone mapping по карте базовой
   яркости (предыдущий кадр, блоки 16x16) сохраняет детали в светах и
   поднимает тени. */
__attribute__((optimize("O2"))) void CombineHdrBlockRow(const uint16_t *a16,
                                                         const uint16_t *b16, uint16_t *out,
                                                         bool swapped,
                                                         const HdrLinearParams &p,
                                                         uint32_t blockRow)
{
    InitHdrTables();
    const uint16_t *longPixels = swapped ? b16 : a16;
    const uint16_t *shortPixels = swapped ? a16 : b16;

    const uint16_t *base0 = hdrBaseMap + blockRow * HdrBlocksX;
    const uint32_t nextRow = blockRow + 1u < HdrBlocksY ? blockRow + 1u : blockRow;
    const uint16_t *base1 = hdrBaseMap + nextRow * HdrBlocksX;
    uint32_t blockSum[HdrBlocksX] = {};

    for (uint32_t r = 0; r < HdrStripLines; ++r) {
        uint16_t rowBase[HdrBlocksX];
        const uint32_t vf = (2u * r + 1u) * 8u;
        for (uint32_t bx = 0; bx < HdrBlocksX; ++bx) {
            rowBase[bx] = uint16_t(
                (uint32_t(base0[bx]) * (256u - vf) + uint32_t(base1[bx]) * vf) >> 8u);
        }

        const uint16_t *longRow = longPixels + r * Display::Width;
        const uint16_t *shortRow = shortPixels + r * Display::Width;
        uint16_t *outRow = out + r * Display::Width;

        for (uint32_t x = 0; x < Display::Width; ++x) {
            const uint16_t va = longRow[x];
            const uint16_t vb = shortRow[x];
            const uint32_t w = hdrShortWeightLut[Rgb565Luma(va)];

            const uint32_t lr5 = (va >> 11) & 31u;
            const uint32_t lg6 = (va >> 5) & 63u;
            const uint32_t lb5 = va & 31u;
            const uint32_t sr5 = (vb >> 11) & 31u;
            const uint32_t sg6 = (vb >> 5) & 63u;
            const uint32_t sb5 = vb & 31u;

            const uint32_t lr8 = (lr5 << 3) | (lr5 >> 2);
            const uint32_t lg8 = (lg6 << 2) | (lg6 >> 4);
            const uint32_t lb8 = (lb5 << 3) | (lb5 >> 2);
            const uint32_t xr = ((lr8 * (256u - w)) + (uint32_t(p.shortR[sr5]) * w)) >> 8u;
            const uint32_t xg = ((lg8 * (256u - w)) + (uint32_t(p.shortG[sg6]) * w)) >> 8u;
            const uint32_t xb = ((lb8 * (256u - w)) + (uint32_t(p.shortB[sb5]) * w)) >> 8u;

            const uint32_t hdrLuma = (77u * xr + 150u * xg + 29u * xb) >> 8u;
            const uint32_t bx = x >> 4;
            blockSum[bx] += hdrLuma;

            const uint32_t hf = (x & 15u) * 16u;
            const uint32_t bx1 = (bx + 1u < HdrBlocksX) ? bx + 1u : bx;
            uint32_t base =
                (uint32_t(rowBase[bx]) * (256u - hf) + uint32_t(rowBase[bx1]) * hf) >> 8u;
            if (base >= HdrScaleLutSize * 4u)
                base = HdrScaleLutSize * 4u - 4u;
            const uint32_t scale = hdrScaleLut[base >> 2];

            uint32_t or8 = (xr * scale) >> 8u;
            uint32_t og8 = (xg * scale) >> 8u;
            uint32_t ob8 = (xb * scale) >> 8u;
            if (or8 > 255u)
                or8 = 255u;
            if (og8 > 255u)
                og8 = 255u;
            if (ob8 > 255u)
                ob8 = 255u;
            outRow[x] = uint16_t(((or8 >> 3u) << 11) | ((og8 >> 2u) << 5) | (ob8 >> 3u));
        }
    }

    uint16_t *nextBase = hdrNextBaseMap + blockRow * HdrBlocksX;
    for (uint32_t bx = 0; bx < HdrBlocksX; ++bx)
        nextBase[bx] = uint16_t(blockSum[bx] >> 8u);
}

__attribute__((optimize("O2"))) void CombineHdrFallback(const uint16_t *a16, const uint16_t *b16,
                                                         uint16_t *out, bool swapped,
                                                         const HdrLinearParams &p)
{
    InitHdrTables();
    const uint16_t *longPixels = swapped ? b16 : a16;
    const uint16_t *shortPixels = swapped ? a16 : b16;
    const uint32_t scale = hdrScaleLut[128u >> 2];
    for (uint32_t i = 0; i < DisplayPixels; ++i) {
        const uint16_t va = longPixels[i];
        const uint16_t vb = shortPixels[i];
        const uint32_t w = hdrShortWeightLut[Rgb565Luma(va)];
        const uint32_t hr5 = (va >> 11) & 31u;
        const uint32_t hg6 = (va >> 5) & 63u;
        const uint32_t hb5 = va & 31u;
        const uint32_t lr8 = (hr5 << 3) | (hr5 >> 2);
        const uint32_t lg8 = (hg6 << 2) | (hg6 >> 4);
        const uint32_t lb8 = (hb5 << 3) | (hb5 >> 2);
        const uint32_t xr =
            ((lr8 * (256u - w)) + uint32_t(p.shortR[(vb >> 11) & 31u]) * w) >> 8u;
        const uint32_t xg =
            ((lg8 * (256u - w)) + uint32_t(p.shortG[(vb >> 5) & 63u]) * w) >> 8u;
        const uint32_t xb =
            ((lb8 * (256u - w)) + uint32_t(p.shortB[vb & 31u]) * w) >> 8u;
        uint32_t r8 = (xr * scale) >> 8u;
        uint32_t g8 = (xg * scale) >> 8u;
        uint32_t b8 = (xb * scale) >> 8u;
        if (r8 > 255u)
            r8 = 255u;
        if (g8 > 255u)
            g8 = 255u;
        if (b8 > 255u)
            b8 = 255u;
        out[i] = uint16_t(((r8 >> 3u) << 11) | ((g8 >> 2u) << 5) | (b8 >> 3u));
    }
}

__attribute__((optimize("O2"))) void AccumulateHdrStats(const uint16_t *a16,
                                                         const uint16_t *b16, uint32_t pixels,
                                                         bool swapped, uint32_t *longHist,
                                                         uint32_t *shortHist, uint32_t &samples)
{
    const uint16_t *hi = swapped ? b16 : a16;
    const uint16_t *lo = swapped ? a16 : b16;
    for (uint32_t i = 0; i < pixels; i += 7u) {
        longHist[(Rgb565Luma(hi[i]) >> 2u) & 63u]++;
        shortHist[(Rgb565Luma(lo[i]) >> 2u) & 63u]++;
        ++samples;
    }
}

/* Перцентиль в промилле (0..1000), чтобы надёжно ловить даже небольшие яркие области. */
__attribute__((optimize("O2"))) uint32_t HistPercentile(const uint32_t *hist, uint32_t total,
                                                         uint32_t permille)
{
    if (total == 0u)
        return 128u;
    const uint32_t target = (total * permille + 999u) / 1000u;
    uint32_t acc = 0;
    for (uint32_t i = 0; i < 64u; ++i) {
        acc += hist[i];
        if (acc >= target)
            return i * 4u + 2u;
    }
    return 255u;
}

bool InitHdrDma()
{
    if (hdrDmaReady)
        return true;

    hdrDma2d = {};
    hdrDma2d.Instance = DMA2D;
    hdrDma2d.Init.Mode = DMA2D_M2M_PFC;
    hdrDma2d.Init.ColorMode = DMA2D_OUTPUT_RGB565;
    hdrDma2d.Init.OutputOffset = 0;
    hdrDma2d.Init.AlphaInverted = DMA2D_REGULAR_ALPHA;
    hdrDma2d.Init.RedBlueSwap = DMA2D_RB_REGULAR;
    hdrDma2d.Init.BytesSwap = DMA2D_BYTES_REGULAR;
    hdrDma2d.Init.LineOffsetMode = DMA2D_LOM_PIXELS;

    hdrDma2d.LayerCfg[DMA2D_FOREGROUND_LAYER].InputOffset = 0;
    hdrDma2d.LayerCfg[DMA2D_FOREGROUND_LAYER].InputColorMode = DMA2D_INPUT_RGB565;
    hdrDma2d.LayerCfg[DMA2D_FOREGROUND_LAYER].AlphaMode = DMA2D_NO_MODIF_ALPHA;
    hdrDma2d.LayerCfg[DMA2D_FOREGROUND_LAYER].InputAlpha = 0xFF;
    hdrDma2d.LayerCfg[DMA2D_FOREGROUND_LAYER].AlphaInverted = DMA2D_REGULAR_ALPHA;
    hdrDma2d.LayerCfg[DMA2D_FOREGROUND_LAYER].RedBlueSwap = DMA2D_RB_REGULAR;

    RETURN_IF_FALSE(HAL_DMA2D_Init(&hdrDma2d) == HAL_OK);
    RETURN_IF_FALSE(HAL_DMA2D_ConfigLayer(&hdrDma2d, DMA2D_FOREGROUND_LAYER) == HAL_OK);
    hdrDmaReady = true;
    return true;
}

bool Dma2dCopy(uint32_t src, uint32_t dst, uint32_t width, uint32_t height)
{
    RETURN_IF_FALSE(InitHdrDma());
    RETURN_IF_FALSE(HAL_DMA2D_Start(&hdrDma2d, src, dst, width, height) == HAL_OK);
    RETURN_IF_FALSE(HAL_DMA2D_PollForTransfer(&hdrDma2d, 50) == HAL_OK);
    return true;
}

} // namespace

static OutputResolution PreviewResolution(const OutputResolution &in)
{
    OutputResolution res = in;
    res.width = Display::Width;
    res.height = Display::Height;

    uint32_t cropW = in.activeWidth;
    uint32_t cropH = uint32_t(((uint64_t)in.activeWidth * res.height + res.width / 2u) / res.width);
    if (cropH > in.activeHeight) {
        cropH = in.activeHeight;
        cropW = uint32_t(((uint64_t)in.activeHeight * res.width + res.height / 2u) / res.height);
    }
    if (cropW > in.activeWidth)
        cropW = in.activeWidth;
    if (cropH > in.activeHeight)
        cropH = in.activeHeight;
    cropW = (cropW + 1u) & ~1u;
    cropH = (cropH + 1u) & ~1u;
    if (cropW > in.activeWidth)
        cropW = in.activeWidth & ~1u;
    if (cropH > in.activeHeight)
        cropH = in.activeHeight & ~1u;
    res.cropWidth = cropW;
    res.cropHeight = cropH;
    res.cropStartX = (in.activeStartX + (in.activeWidth - cropW) / 2u) & ~1u;
    res.cropStartY = (in.activeStartY + (in.activeHeight - cropH) / 2u) & ~1u;
    return res;
}

/* PSRAM некэшируемая: с ней работают VENC/DCMIPP/LTDC и DMA2D, а CPU
   обменивается с ними только через внутренние буферы-полосы. */
static void MpuConfigPsramNonCacheable()
{
    HAL_MPU_Disable();

    MPU_Attributes_InitTypeDef attr = {};
    attr.Number = MPU_ATTRIBUTES_NUMBER0;
    attr.Attributes = INNER_OUTER(MPU_NOT_CACHEABLE);
    HAL_MPU_ConfigMemoryAttributes(&attr);

    attr.Number = MPU_ATTRIBUTES_NUMBER1;
    attr.Attributes = INNER_OUTER(MPU_RW_ALLOCATE | MPU_WRITE_BACK);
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

    /* Внутренние полосы HDR кэшируемые: DMA2D и CPU обмениваются ими
       с явным Clean/Invalidate по 16-строчным блокам. */
    const uintptr_t stripsBase =
        reinterpret_cast<uintptr_t>(&hdrStrips) & ~reinterpret_cast<uintptr_t>(0x1Fu);
    const uintptr_t stripsLimit =
        (reinterpret_cast<uintptr_t>(&hdrStrips) + sizeof(hdrStrips) - 1u) |
        reinterpret_cast<uintptr_t>(0x1Fu);
    region.Number = MPU_REGION_NUMBER1;
    region.BaseAddress = uint32_t(stripsBase);
    region.LimitAddress = uint32_t(stripsLimit);
    region.AttributesIndex = MPU_ATTRIBUTES_NUMBER1;
    HAL_MPU_ConfigRegion(&region);

    HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);
}

void App::Init()
{
    HAL_Init();
    MpuConfigPsramNonCacheable();
    SCB_EnableICache();
    SCB_EnableDCache();
    SystemClock_Config();
    MX_GPIO_Init();

    Psram psram;
    psram.Init();
    Cdc::Init();

    BpcAuto<Pipe1<&hdcmipp>>::set(camera.isp(), false);

    SystemIsolation_Config();

    /* Тач инициализируем до LCD: сброс GT911 использует общую с LCD линию PE1. */
    Touch::Init();
    Display::Init();
    Ui::Init(commands);

    camera.probe();
    Ui::SetSensorName(camera.sensorName());
    Ui::SetHdrSupported(camera.hdrSupported());
    const OutputResolution bootRes = camera.resolveOutput(0, 0);
    camera.init(bootRes, videoFormat);

    /* Начальные значения меню — те же, что camera.py отправляет при подключении. */
    {
        const UiState &st = Ui::State();
        uint32_t lut[9];
        for (uint8_t i = 0; i < 9; ++i) lut[i] = st.contrastLut[i];
        commands.OnWhiteBalance(st.wbR, st.wbG, st.wbB);
        commands.OnIspExposure(1000);
        commands.OnBlackLevel(st.blcR, st.blcG, st.blcB);
        commands.OnContrastLut(lut);
        commands.OnContrastEnable(st.contrastEnable);
        commands.OnGammaEnable(st.gammaEnable);
        commands.OnBadPixelEnable(st.bprEnable);
        commands.OnBadPixelStrength(st.bprStrength);
        commands.OnExposure(st.exposureUs);
        commands.OnGain(st.gainCode * 300u);
    }

    const OutputResolution displayRes = PreviewResolution(bootRes);
    display.config().bits = bitDepth;
    display.init(displayRes, VideoFormat::Rgb565, uint32_t(uintptr_t(Display::FrameBuffer())));
    display.startStream();
    camera.startCapture();
    displayGamma = false;

    jpeg.Init(camera.width(), camera.height(), 82, videoFormat);

    const uint32_t now = HAL_GetTick();
    fps.Reset(now);
    bpr.Reset(now);
    aeNextMs = 0;
    awbNextMs = 0;
    aeHoldUntilMs = now + SettleMs;
    awbHoldUntilMs = now + SettleMs;
    lastClipMs = 0;
}

void App::Run()
{
    ux_system_tasks_run();

    const uint32_t now = HAL_GetTick();
    Ui::PollTouch();

    if (fps.Take(now)) {
        uint32_t sensorFrames = 0;
        if (hdrActive) {
            const uint32_t seq = Csi1::HdrSeq();
            sensorFrames = seq - hdrFpsSeq;
            hdrFpsSeq = seq;
        } else {
            hdrFpsSeq = 0;
        }
        const uint32_t displayFrames = hdrActive ? hdrMergedFrames : Csi1::TakePipe2Frames();
        hdrMergedFrames = 0;
        Ui::SetHdrTiming(hdrMergeMs, hdrEncodeMs);
        Ui::SetHdrDetailTiming(hdrDmaMs, hdrCpuMs);
        Ui::Update(displayFrames, hdrActive ? sensorFrames : Csi1::TakePipe1Frames(),
                   encodedFrames);
        encodedFrames = 0;
    }

    if (bpr.Take(now)) {
        BpcAuto<Pipe1<&hdcmipp>>::step(camera.isp(), camera.gainMdb());
        uint32_t bad = 0;
        auto &pipe = camera.isp();
        (void)pipe.bpc().readCount(&bad);
        const uint8_t flags = uint8_t((pipe.bpc().isEnabled() ? 1u : 0u) |
                                      (BpcAuto<Pipe1<&hdcmipp>>::isEnabled() ? 2u : 0u));
        Ui::SetBadPixelStatus(flags, uint8_t(pipe.bpc().strength()), uint16_t(bad));
    }

    HandleAuto(now);
    HandleHdr(now);
    HandleClipWarn(now);
    HandleDisplayGamma();

    protocol.Poll(commands);

    /* Локальные операции из меню не должны ждать освобождения USB:
       если хост не читает CDC, кадр может висеть в отправке бесконечно. */
    if (commands.HasPendingConfiguration())
        HandleConfiguration();
    if (commands.TakeBlackLevelCalibration())
        HandleBlackLevelCalibration();
    if (commands.TakeBadPixelStatus())
        HandleBadPixelStatus();
    if (hdrActive) {
        if (hdrFramePending && !protocol.IsSending()) {
            hdrFramePending = false;
            EncodeHdrFrame(hdrFrameBuffer);
        }
    } else if (!protocol.IsSending() && Csi1::IsReady()) {
        HandleVideoFrame();
    }

    if (protocol.IsSending())
        protocol.PollFrame();
}

void App::HandleConfiguration()
{
    ApplyPipeline();
}

void App::ApplyPipeline()
{
    commands.ApplyPendingConfiguration(sensorMode, bitDepth, outputMode, videoFormat);
    const bool wantHdr = Ui::State().hdr && camera.hdrSupported();
    if (wantHdr != hdrActive) {
        hdrActive = wantHdr;
        hdrFramePending = false;
        hdrTarget = 0;
        hdrLastSeq = 0;
    }

    const OutputResolution res =
        hdrActive ? camera.resolveOutputSize(Display::Width, Display::Height, sensorMode)
                  : camera.resolveOutput(outputMode, sensorMode);

    display.stop();
    camera.stop();
    camera.setHdr(hdrActive);
    camera.setMode(sensorMode, bitDepth);

    if (hdrActive) {
        const UiState &st = Ui::State();
        camera.setHdrExposure(st.hdrLongUs, st.hdrShortUs);
        appliedHdrLongUs = st.hdrLongUs;
        appliedHdrShortUs = st.hdrShortUs;
        camera.configureHdr(res, VideoFormat::Rgb565,
                            uint32_t(uintptr_t(Display::HdrCaptureBuffer(0))),
                            uint32_t(uintptr_t(Display::HdrCaptureBuffer(1))));
        InitHdrTables();
        ResetHdrBaseMap();
        hdrAutoWas = Ui::State().hdrAuto;
        ResetHdrStats();
        jpeg.Init(Display::Width, Display::Height, 82, VideoFormat::Rgb565);
        Display::ShowVideoBuffer(Display::FrameBuffer());
        hdrFramePending = false;
        hdrLastSeq = 0;
        hdrTarget = 0;
        hdrMergedFrames = 0;
        camera.startHdrCapture();
    } else {
        camera.configure(res, videoFormat);
        const OutputResolution displayRes = PreviewResolution(res);
        display.config().bits = bitDepth;
        display.init(displayRes, VideoFormat::Rgb565,
                     uint32_t(uintptr_t(Display::FrameBuffer())));
        display.startStream();
        camera.startCapture();
        Display::ShowVideoBuffer(Display::FrameBuffer());
        jpeg.Init(camera.width(), camera.height(), 82, videoFormat);
    }
    displayGamma = false;

    /* Синхронизировать состояние меню с фактическими режимами. */
    Ui::State().outputMode = outputMode;
    Ui::State().bitDepth = bitDepth;
    Ui::State().videoFormat = uint8_t(videoFormat);
    Ui::NotifyConfigChanged();

    const uint32_t now = HAL_GetTick();
    aeLumaValid = false;
    awbValid = false;
    aeNextMs = now + AeIntervalMs;
    awbNextMs = now + AwbIntervalMs;
    aeHoldUntilMs = now + SettleMs;
    awbHoldUntilMs = now + SettleMs;
}

void App::HandleBlackLevelCalibration()
{
    if (hdrActive) {
        Ui::SetBlcResult(false, 0, 0, 0);
        protocol.StartBlackLevelFrame(false, 0, 0, 0);
        return;
    }

    const OutputResolution raw = camera.resolveOutput(outputMode, sensorMode);
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;

    camera.stop();
    bool started = camera.startStream();
    bool ok = false;
    if (started)
        ok = BlcCalibration<Pipe1<&hdcmipp>>::calibrate(camera.isp(), raw.sensorWidth,
                                                        raw.sensorHeight, bitDepth, &r, &g, &b);
    if (ok)
        camera.config().blackLevel = IspTypes::BlackLevel(r, g, b);
    camera.stop();
    camera.startCapture();

    Ui::SetBlcResult(ok, r, g, b);
    protocol.StartBlackLevelFrame(ok, r, g, b);
}

void App::HandleBadPixelStatus()
{
    uint32_t bad = 0;
    auto &pipe = camera.isp();
    (void)pipe.bpc().readCount(&bad);
    const uint8_t flags = uint8_t((pipe.bpc().isEnabled() ? 1u : 0u) |
                                  (BpcAuto<Pipe1<&hdcmipp>>::isEnabled() ? 2u : 0u));
    Ui::SetBadPixelStatus(flags, uint8_t(pipe.bpc().strength()), uint16_t(bad));
    protocol.StartBadPixelFrame(flags, uint8_t(pipe.bpc().strength()), uint16_t(bad));
}

void App::HandleVideoFrame()
{
    uint8_t *jpgImage = reinterpret_cast<uint8_t *>(JpgImageAddr);
    uint32_t len = 0;
    if (videoFormat == VideoFormat::Rgb565) {
        len = jpeg.EncodeRgb(camera.frameBuffer(), jpgImage, JpgImageLen);
    } else {
        uint8_t *y = camera.frameBuffer();
        uint8_t *v = y + camera.rawImageYLen();
        uint8_t *u = v + camera.rawImageCLen();
        len = jpeg.Encode(y, u, v, jpgImage, JpgImageLen);
    }
    camera.startCapture();
    if (len) {
        ++encodedFrames;
        protocol.StartJpegFrame(jpgImage, len, uint16_t(camera.width()), uint16_t(camera.height()));
    }
}

void App::EncodeHdrFrame(const uint8_t *buffer)
{
    if (buffer == nullptr)
        return;
    const uint32_t t0 = HAL_GetTick();
    uint8_t *jpgImage = reinterpret_cast<uint8_t *>(JpgImageAddr);
    const uint32_t len = jpeg.EncodeRgb(buffer, jpgImage, JpgImageLen);
    hdrEncodeMs = HAL_GetTick() - t0;
    if (len) {
        ++encodedFrames;
        protocol.StartJpegFrame(jpgImage, len, uint16_t(Display::Width),
                                uint16_t(Display::Height));
    }
}

void App::MergeHdrFrame()
{
    const uint32_t t0 = HAL_GetTick();
    uint8_t *cap0 = Display::HdrCaptureBuffer(0);
    uint8_t *cap1 = Display::HdrCaptureBuffer(1);
    uint8_t *target = Display::HdrOutputBuffer(hdrTarget);

    bool dmaOk = true;
    const bool swapped = DetermineHdrSwap(reinterpret_cast<const uint16_t *>(cap0),
                                           reinterpret_cast<const uint16_t *>(cap1));
    constexpr uint32_t rowBytes = Display::Width * Display::BytesPerPixel;
    constexpr int32_t stripBytes = int32_t(HdrStripPixels * sizeof(uint16_t));
    uint32_t dmaMs = 0;
    uint32_t cpuMs = 0;
    const UiState &st = Ui::State();
    HdrLinearParams params;
    BuildHdrLinearParams(st.hdrLongUs, st.hdrShortUs, params);

    uint32_t blockRow = 0;
    for (uint32_t y = 0; y < Display::Height; y += HdrStripLines, ++blockRow) {
        const uint32_t lines = HdrStripLines;
        const uint32_t pixels = Display::Width * lines;
        const uint32_t offset = y * rowBytes;

        uint32_t t = HAL_GetTick();
        const bool copyIn0 = Dma2dCopy(uint32_t(uintptr_t(cap0 + offset)),
                                       uint32_t(uintptr_t(hdrStrips.a)), Display::Width, lines);
        dmaMs += HAL_GetTick() - t;
        t = HAL_GetTick();
        const bool copyIn1 = Dma2dCopy(uint32_t(uintptr_t(cap1 + offset)),
                                       uint32_t(uintptr_t(hdrStrips.b)), Display::Width, lines);
        dmaMs += HAL_GetTick() - t;
        if (!copyIn0 || !copyIn1) {
            dmaOk = false;
            break;
        }
        t = HAL_GetTick();
        SCB_InvalidateDCache_by_Addr(hdrStrips.a, stripBytes);
        SCB_InvalidateDCache_by_Addr(hdrStrips.b, stripBytes);
        if (Ui::State().hdrAuto)
            AccumulateHdrStats(hdrStrips.a, hdrStrips.b, pixels, swapped, hdrLongHist,
                               hdrShortHist, hdrHistSamples);
        CombineHdrBlockRow(hdrStrips.a, hdrStrips.b, hdrStrips.out, swapped, params, blockRow);
        SCB_CleanDCache_by_Addr(hdrStrips.out, stripBytes);
        cpuMs += HAL_GetTick() - t;
        t = HAL_GetTick();
        const bool copyOut = Dma2dCopy(uint32_t(uintptr_t(hdrStrips.out)),
                                       uint32_t(uintptr_t(target + offset)), Display::Width,
                                       lines);
        dmaMs += HAL_GetTick() - t;
        if (!copyOut) {
            dmaOk = false;
            break;
        }
    }
    hdrDmaMs = dmaMs;
    hdrCpuMs = cpuMs;

    if (dmaOk) {
        memcpy(hdrBaseMap, hdrNextBaseMap, sizeof(hdrBaseMap));
    } else {
        const uint16_t *a16 = reinterpret_cast<const uint16_t *>(cap0);
        const uint16_t *b16 = reinterpret_cast<const uint16_t *>(cap1);
        uint16_t *out = reinterpret_cast<uint16_t *>(target);
        CombineHdrFallback(a16, b16, out, DetermineHdrSwap(a16, b16), params);
    }

    Display::ShowVideoBuffer(target);
    hdrFrameBuffer = target;
    hdrFramePending = true;
    hdrTarget ^= 1u;
    ++hdrMergedFrames;
    hdrMergeMs = HAL_GetTick() - t0;
}

void App::HandleAuto(uint32_t now)
{
    UiState &st = Ui::State();

    if (st.aeAuto != prevAeAuto) {
        prevAeAuto = st.aeAuto;
        aeLumaValid = false;
        aeNextMs = now + AeIntervalMs;
        aeHoldUntilMs = now + SettleMs;
    }
    if (st.awbAuto != prevAwbAuto) {
        prevAwbAuto = st.awbAuto;
        awbValid = false;
        awbNextMs = now + AwbIntervalMs;
        awbHoldUntilMs = now + SettleMs;
    }

    if (st.hdr || (!st.aeAuto && !st.awbAuto))
        return;

    const bool aeDue = st.aeAuto && now >= aeNextMs && now >= aeHoldUntilMs;
    const bool awbDue = st.awbAuto && now >= awbNextMs && now >= awbHoldUntilMs;
    if (!aeDue && !awbDue)
        return;

    PreviewStats stats;
    SamplePreview(stats);

    if (aeDue) {
        aeNextMs = now + AeIntervalMs;
        if (stats.mean > 0.0f) {
            if (!aeLumaValid) {
                aeLuma = stats.mean;
                aeHi = stats.p99;
                aeLumaValid = true;
            } else {
                aeLuma = (1.0f - AeEmaAlpha) * aeLuma + AeEmaAlpha * stats.mean;
                aeHi = (1.0f - AeEmaAlpha) * aeHi + AeEmaAlpha * stats.p99;
            }

            const float ev = float(st.aeEv10) / 10.0f;
            const float evScale = std::pow(2.0f, ev);
            const float target = ClampF(AeTarget * evScale, 20.0f, 230.0f);
            const float minMean = ClampF(AeMinMean * evScale, 30.0f, 200.0f);

            float ratio = 1.0f;
            if (std::fabs(aeLuma - target) > AeDeadband)
                ratio = target / (aeLuma > 1.0f ? aeLuma : 1.0f);

            if (aeHi > AeHighlightMax) {
                float hiRatio = AeHighlightMax / (aeHi > 1.0f ? aeHi : 1.0f);
                const float floorRatio = minMean / (aeLuma > 1.0f ? aeLuma : 1.0f);
                if (hiRatio < floorRatio)
                    hiRatio = floorRatio;
                if (hiRatio < ratio)
                    ratio = hiRatio;
            }

            if (ratio < 1.0f / AeMaxStep)
                ratio = 1.0f / AeMaxStep;
            if (ratio > AeMaxStep)
                ratio = AeMaxStep;

            if (std::fabs(ratio - 1.0f) >= 0.01f) {
                const uint32_t exp = st.exposureUs;
                const uint32_t code = st.gainCode;
                const uint32_t newExp =
                    SnapExposure(uint32_t(float(exp) * ratio + 0.5f), FlickerStep());
                const float achieved = float(newExp) / float(exp > 0 ? exp : 1u);
                const float rest = ratio / achieved;

                uint32_t newCode = code;
                if (std::fabs(rest - 1.0f) > 0.02f) {
                    int32_t delta =
                        int32_t(20.0f * std::log10(rest) / 0.3f + (rest >= 1.0f ? 0.5f : -0.5f));
                    if (delta < -8)
                        delta = -8;
                    if (delta > 8)
                        delta = 8;
                    int32_t v = int32_t(code) + delta;
                    if (v < 0)
                        v = 0;
                    if (v > int32_t(GainMaxCode))
                        v = int32_t(GainMaxCode);
                    newCode = uint32_t(v);
                }

                if (newExp != exp || newCode != code) {
                    Ui::SetAutoExposure(newExp, newCode);
                    commands.OnExposure(newExp);
                    commands.OnGain(newCode * 300u);
                    aeLumaValid = false;
                    aeHoldUntilMs = now + SettleMs;
                }
            }
        }
    }

    if (awbDue) {
        awbNextMs = now + AwbIntervalMs;
        if (stats.maskCount >= 50 && stats.mr > 1.0f && stats.mg > 1.0f && stats.mb > 1.0f) {
            float ratioR = ClampF(stats.mg / stats.mr, 0.5f, 2.0f);
            float ratioB = ClampF(stats.mg / stats.mb, 0.5f, 2.0f);
            float nr = float(st.wbR) * std::pow(ratioR, AwbAlpha);
            float nb = float(st.wbB) * std::pow(ratioB, AwbAlpha);
            if (nr < 250.0f)
                nr = 250.0f;
            if (nr > 4000.0f)
                nr = 4000.0f;
            if (nb < 250.0f)
                nb = 250.0f;
            if (nb > 4000.0f)
                nb = 4000.0f;
            const uint32_t r = uint32_t(nr + 0.5f);
            const uint32_t b = uint32_t(nb + 0.5f);
            if (r != st.wbR || b != st.wbB) {
                Ui::SetAutoWhiteBalance(r, b);
                commands.OnWhiteBalance(r, st.wbG, b);
                awbHoldUntilMs = now + SettleMs;
            }
        }
    }
}

void App::ResetHdrStats()
{
    memset(hdrLongHist, 0, sizeof(hdrLongHist));
    memset(hdrShortHist, 0, sizeof(hdrShortHist));
    hdrHistSamples = 0;
    hdrAutoLastMs = HAL_GetTick();
}

void App::HandleHdrAuto(uint32_t now)
{
    const UiState &st = Ui::State();
    if (!st.hdrAuto || hdrHistSamples < 200u || now - hdrAutoLastMs < 300u)
        return;

    const uint32_t longP = HistPercentile(hdrLongHist, hdrHistSamples, 200u);
    const uint32_t shortP = HistPercentile(hdrShortHist, hdrHistSamples, 995u);

    uint32_t longUs = st.hdrLongUs;
    uint32_t shortUs = st.hdrShortUs;
    if (longP < 85u)
        longUs = longUs * 6u / 5u;
    else if (longP > 140u)
        longUs = longUs * 5u / 6u;
    if (shortP < 185u)
        shortUs = shortUs * 6u / 5u;
    else if (shortP > 235u)
        shortUs = shortUs * 5u / 6u;

    CLAMP_VALUE(longUs, 100u, 33000u);
    CLAMP_VALUE(shortUs, 10u, 2000u);
    const uint32_t maxShort = longUs / 2u < 2000u ? longUs / 2u : 2000u;
    const uint32_t minShort = longUs / 32u > 10u ? longUs / 32u : 10u;
    if (shortUs > maxShort)
        shortUs = maxShort;
    if (shortUs < minShort)
        shortUs = minShort;

    if (longUs != st.hdrLongUs || shortUs != st.hdrShortUs) {
        Ui::SetAutoHdrExposure(longUs, shortUs);
        camera.setHdrExposure(longUs, shortUs);
        appliedHdrLongUs = longUs;
        appliedHdrShortUs = shortUs;
    }
    ResetHdrStats();
}

void App::HandleHdr(uint32_t now)
{
    const bool want = Ui::State().hdr && camera.hdrSupported();
    if (want != hdrActive) {
        ApplyPipeline();
        return;
    }
    if (!hdrActive)
        return;

    const UiState &st = Ui::State();
    if (st.hdrAuto != hdrAutoWas) {
        hdrAutoWas = st.hdrAuto;
        ResetHdrStats();
    }
    if (st.hdrLongUs != appliedHdrLongUs || st.hdrShortUs != appliedHdrShortUs) {
        camera.setHdrExposure(st.hdrLongUs, st.hdrShortUs);
        appliedHdrLongUs = st.hdrLongUs;
        appliedHdrShortUs = st.hdrShortUs;
    }
    HandleHdrAuto(now);

    const uint32_t seq = Csi1::HdrSeq();
    if (seq - hdrLastSeq < 2u)
        return;
    hdrLastSeq = seq;
    MergeHdrFrame();
}

void App::HandleClipWarn(uint32_t now)
{
    if (!Ui::State().clipWarn || hdrActive)
        return;
    if (now - lastClipMs < 100u)
        return;
    lastClipMs = now;

    uint16_t *pixels = reinterpret_cast<uint16_t *>(Display::FrameBuffer());
    constexpr uint16_t Magenta = 0xF81Fu;
    for (uint32_t i = 0; i < DisplayPixels; ++i) {
        const uint16_t v = pixels[i];
        const uint32_t r5 = (v >> 11) & 0x1Fu;
        const uint32_t g6 = (v >> 5) & 0x3Fu;
        const uint32_t b5 = v & 0x1Fu;
        const uint32_t r = (r5 << 3) | (r5 >> 2);
        const uint32_t g = (g6 << 2) | (g6 >> 4);
        const uint32_t b = (b5 << 3) | (b5 >> 2);
        const uint32_t luma = (77u * r + 150u * g + 29u * b) >> 8;
        if (luma >= 250u)
            pixels[i] = Magenta;
    }
}

void App::HandleDisplayGamma()
{
    if (hdrActive)
        return;
    const bool g = Ui::State().gammaEnable;
    if (g == displayGamma)
        return;
    displayGamma = g;
    if (g)
        display.isp().gamma().enable();
    else
        display.isp().gamma().disable();
}
