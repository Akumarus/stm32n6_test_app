#include "ui.hpp"
#include "../usb/camera_command_handler.hpp"
#include "display.hpp"
#include "font5x8.hpp"
#include "touch.hpp"
#include <cmath>
#include <cstring>

namespace {

constexpr uint32_t MenuWidth = 360;
constexpr int32_t MenuTabWidth = 40;
constexpr int32_t MenuTabHeight = 104;
constexpr int32_t MenuTabHitPadding = 8;
constexpr int32_t MenuAnimIntervalMs = 22;
constexpr int32_t MenuAnimStepPx = 20;
constexpr uint32_t OverlayClearWidth = MenuWidth + 120; /* меню + язычок */
constexpr uint32_t StatusClearWidth = 420;              /* статус справа сверху */
constexpr uint32_t StatusClearHeight = 32;

constexpr uint32_t ColorPanel = 0xFF1E1E1E;
constexpr uint32_t ColorRow = 0xFF242424;
constexpr uint32_t ColorHeader = 0xFFE0A040;
constexpr uint32_t ColorLabel = 0xFFD0D0D0;
constexpr uint32_t ColorValue = 0xFFFFFFFF;
constexpr uint32_t ColorControl = 0xFF303030;
constexpr uint32_t ColorControlBorder = 0xFF555555;
constexpr uint32_t ColorAccent = 0xFF4A90E2;
constexpr uint32_t ColorButton = 0xFF354A6A;
constexpr uint32_t ColorButtonBorder = 0xFF6A8FBF;
constexpr uint32_t ColorOn = 0xFF4CAF50;
constexpr uint32_t ColorMuted = 0xFF8A8A8A;

enum ItemId : uint8_t {
    ITEM_HEADER_VIDEO,
    ITEM_OUTPUT,
    ITEM_BIT_DEPTH,
    ITEM_VIDEO_FORMAT,
    ITEM_HDR,
    ITEM_HDR_AUTO,
    ITEM_HDR_LONG,
    ITEM_HDR_SHORT,

    ITEM_HEADER_EXPOSURE,
    ITEM_AE_AUTO,
    ITEM_EXPOSURE,
    ITEM_GAIN,

    ITEM_HEADER_WB,
    ITEM_AWB_AUTO,
    ITEM_WB_R,
    ITEM_WB_B,
    ITEM_WB_RESET,

    ITEM_HEADER_ISP_EXP,
    ITEM_ISP_EV,

    ITEM_HEADER_BLC,
    ITEM_BLC_CAL,
    ITEM_BLC_STATUS,
    ITEM_BLC_R,
    ITEM_BLC_G,
    ITEM_BLC_B,
    ITEM_BLC_RESET,

    ITEM_HEADER_CONTRAST,
    ITEM_CONTRAST_EN,
    ITEM_CONTRAST_PRESET,
    ITEM_LUT0,
    ITEM_LUT1,
    ITEM_LUT2,
    ITEM_LUT3,
    ITEM_LUT4,
    ITEM_LUT5,
    ITEM_LUT6,
    ITEM_LUT7,
    ITEM_LUT8,
    ITEM_CONTRAST_RESET,

    ITEM_HEADER_GAMMA,
    ITEM_GAMMA_EN,

    ITEM_HEADER_BPR,
    ITEM_BPR_EN,
    ITEM_BPR_AUTO,
    ITEM_BPR_STRENGTH,
    ITEM_BPR_STATUS,

    ITEM_COUNT
};

enum class ItemKind : uint8_t { Header, Toggle, Choice, Slider, CompactSlider, Button, Status };

const char *const OutputOptions[] = {"640x480", "1280x720", "1920x1080", "2560x1440"};
const char *const BitOptions[] = {"10 bit", "12 bit"};
const char *const FormatOptions[] = {"RGB565", "YUV420"};
const char *const PresetOptions[] = {"USER", "1x", "RM 2x", "1.5x", "2.5x", "3x", "SH 4x", "MID 2x"};

struct ItemDef
{
    ItemKind kind;
    ItemId id;
    const char *label;
    int32_t min;
    int32_t max;
    const char *const *options;
    uint8_t optionCount;
};

const ItemDef Items[] = {
    {ItemKind::Header, ITEM_HEADER_VIDEO, "VIDEO", 0, 0, nullptr, 0},
    {ItemKind::Choice, ITEM_OUTPUT, "Output", 0, 3, OutputOptions, 4},
    {ItemKind::Choice, ITEM_BIT_DEPTH, "Bits", 0, 1, BitOptions, 2},
    {ItemKind::Choice, ITEM_VIDEO_FORMAT, "Format", 0, 1, FormatOptions, 2},
    {ItemKind::Toggle, ITEM_HDR, "HDR (HW)", 0, 1, nullptr, 0},
    {ItemKind::Toggle, ITEM_HDR_AUTO, "HDR Auto", 0, 1, nullptr, 0},
    {ItemKind::CompactSlider, ITEM_HDR_LONG, "HDR Long", 100, 33000, nullptr, 0},
    {ItemKind::CompactSlider, ITEM_HDR_SHORT, "HDR Short", 10, 2000, nullptr, 0},

    {ItemKind::Header, ITEM_HEADER_EXPOSURE, "EXPOSURE / GAIN", 0, 0, nullptr, 0},
    {ItemKind::Toggle, ITEM_AE_AUTO, "Auto AE", 0, 1, nullptr, 0},
    {ItemKind::Slider, ITEM_EXPOSURE, "Exposure, us", 10, 33000, nullptr, 0},
    {ItemKind::Slider, ITEM_GAIN, "Gain, 0.3 dB", 0, 100, nullptr, 0},

    {ItemKind::Header, ITEM_HEADER_WB, "WHITE BALANCE", 0, 0, nullptr, 0},
    {ItemKind::Toggle, ITEM_AWB_AUTO, "Auto WB", 0, 1, nullptr, 0},
    {ItemKind::Slider, ITEM_WB_R, "WB R", 250, 4000, nullptr, 0},
    {ItemKind::Slider, ITEM_WB_B, "WB B", 250, 4000, nullptr, 0},
    {ItemKind::Button, ITEM_WB_RESET, "Reset WB", 0, 0, nullptr, 0},

    {ItemKind::Header, ITEM_HEADER_ISP_EXP, "ISP EXPOSURE", 0, 0, nullptr, 0},
    {ItemKind::Slider, ITEM_ISP_EV, "ISP EV x10", -20, 30, nullptr, 0},

    {ItemKind::Header, ITEM_HEADER_BLC, "BLACK LEVEL (BLC)", 0, 0, nullptr, 0},
    {ItemKind::Button, ITEM_BLC_CAL, "Calibrate BLC", 0, 0, nullptr, 0},
    {ItemKind::Status, ITEM_BLC_STATUS, "", 0, 0, nullptr, 0},
    {ItemKind::CompactSlider, ITEM_BLC_R, "BLC R", 0, 255, nullptr, 0},
    {ItemKind::CompactSlider, ITEM_BLC_G, "BLC G", 0, 255, nullptr, 0},
    {ItemKind::CompactSlider, ITEM_BLC_B, "BLC B", 0, 255, nullptr, 0},
    {ItemKind::Button, ITEM_BLC_RESET, "Reset BLC", 0, 0, nullptr, 0},

    {ItemKind::Header, ITEM_HEADER_CONTRAST, "CONTRAST", 0, 0, nullptr, 0},
    {ItemKind::Toggle, ITEM_CONTRAST_EN, "Contrast ON", 0, 1, nullptr, 0},
    {ItemKind::Choice, ITEM_CONTRAST_PRESET, "Preset", 0, 7, PresetOptions, 8},
    {ItemKind::CompactSlider, ITEM_LUT0, "LUT0", 0, 63, nullptr, 0},
    {ItemKind::CompactSlider, ITEM_LUT1, "LUT1", 0, 63, nullptr, 0},
    {ItemKind::CompactSlider, ITEM_LUT2, "LUT2", 0, 63, nullptr, 0},
    {ItemKind::CompactSlider, ITEM_LUT3, "LUT3", 0, 63, nullptr, 0},
    {ItemKind::CompactSlider, ITEM_LUT4, "LUT4", 0, 63, nullptr, 0},
    {ItemKind::CompactSlider, ITEM_LUT5, "LUT5", 0, 63, nullptr, 0},
    {ItemKind::CompactSlider, ITEM_LUT6, "LUT6", 0, 63, nullptr, 0},
    {ItemKind::CompactSlider, ITEM_LUT7, "LUT7", 0, 63, nullptr, 0},
    {ItemKind::CompactSlider, ITEM_LUT8, "LUT8", 0, 63, nullptr, 0},
    {ItemKind::Button, ITEM_CONTRAST_RESET, "Reset Contrast 1x", 0, 0, nullptr, 0},

    {ItemKind::Header, ITEM_HEADER_GAMMA, "GAMMA", 0, 0, nullptr, 0},
    {ItemKind::Toggle, ITEM_GAMMA_EN, "Gamma 2.2", 0, 1, nullptr, 0},

    {ItemKind::Header, ITEM_HEADER_BPR, "BAD PIXEL REMOVAL", 0, 0, nullptr, 0},
    {ItemKind::Toggle, ITEM_BPR_EN, "BPR ON", 0, 1, nullptr, 0},
    {ItemKind::Toggle, ITEM_BPR_AUTO, "BPR auto", 0, 1, nullptr, 0},
    {ItemKind::CompactSlider, ITEM_BPR_STRENGTH, "BPR", 0, 7, nullptr, 0},
    {ItemKind::Status, ITEM_BPR_STATUS, "", 0, 0, nullptr, 0},
};

constexpr uint32_t ItemCount = sizeof(Items) / sizeof(Items[0]);
static_assert(ItemCount == ITEM_COUNT, "item table mismatch");

constexpr uint8_t ContrastPresets[7][9] = {
    {16, 16, 16, 16, 16, 16, 16, 16, 16},
    {32, 32, 32, 27, 23, 20, 18, 17, 16},
    {24, 24, 24, 21, 19, 18, 17, 16, 16},
    {40, 40, 40, 33, 27, 23, 20, 18, 16},
    {48, 48, 48, 38, 31, 26, 22, 19, 16},
    {63, 58, 45, 34, 27, 22, 19, 17, 16},
    {16, 20, 26, 32, 32, 26, 21, 18, 16},
};

constexpr uint32_t FlickerSteps[3] = {0, 10000, 8333};

UiState state;
CameraCommandHandler *commands = nullptr;

uint32_t displayFps_ = 0;
uint32_t sensorFps_ = 0;
uint32_t encodedFps_ = 0;
bool fpsInitialized_ = false;

int32_t scrollY_ = 0;
int32_t totalHeight_ = 0;
bool menuHidden_ = false;
int32_t menuOffset_ = 0;
uint32_t menuAnimLastMs_ = 0;
int32_t drawOffsetX_ = 0;
char sensorName_[16] = "NO CAMERA";
bool hdrSupported_ = false;
uint32_t hdrMergeMs_ = 0;
uint32_t hdrEncodeMs_ = 0;
uint32_t hdrDmaMs_ = 0;
uint32_t hdrCpuMs_ = 0;

struct Rect
{
    int16_t x = 0;
    int16_t y = 0;
    int16_t w = 0;
    int16_t h = 0;
};

struct Layout
{
    Rect row;
    Rect ctrl;
};

Layout layouts_[ItemCount];

enum class DragMode : uint8_t { None, Scroll, Slider, PendingTap, PendingSlider, MenuTab };
DragMode dragMode_ = DragMode::None;
ItemId activeSlider_ = ITEM_COUNT;
ItemId pendingItem_ = ITEM_COUNT;
int16_t pressX_ = 0;
int16_t pressY_ = 0;
int16_t dragStartY_ = 0;
int32_t dragStartScroll_ = 0;
bool touchPressed_ = false;
uint32_t lastTouchPollMs_ = 0;

bool IsHdrItem(ItemId id)
{
    return id == ITEM_HDR || id == ITEM_HDR_AUTO || id == ITEM_HDR_LONG || id == ITEM_HDR_SHORT;
}

bool IsItemVisible(ItemId id)
{
    return hdrSupported_ || !IsHdrItem(id);
}

void RenderMenu();

void FormatUnsigned(char *out, uint32_t value, bool negative = false)
{
    char tmp[12];
    uint8_t n = 0;
    do {
        tmp[n++] = char('0' + value % 10u);
        value /= 10u;
    } while (value != 0);

    char *p = out;
    if (negative)
        *p++ = '-';
    while (n > 0)
        *p++ = tmp[--n];
    *p = '\0';
}

void FormatFixed(char *out, int32_t value, uint8_t decimals, const char *suffix)
{
    const bool negative = value < 0;
    uint32_t v = negative ? uint32_t(-value) : uint32_t(value);
    uint32_t scale = 1;
    for (uint8_t i = 0; i < decimals; ++i)
        scale *= 10u;

    char *p = out;
    if (negative)
        *p++ = '-';
    FormatUnsigned(p, v / scale);
    p += strlen(p);
    if (decimals > 0) {
        *p++ = '.';
        uint32_t frac = v % scale;
        uint32_t div = scale / 10u;
        while (div > 0) {
            *p++ = char('0' + (frac / div) % 10u);
            div /= 10u;
        }
    }
    *p = '\0';
    if (suffix != nullptr && *suffix != '\0') {
        while (*suffix != '\0')
            *p++ = *suffix++;
        *p = '\0';
    }
}

int32_t DefValue(ItemId id)
{
    switch (id) {
        case ITEM_OUTPUT: return state.outputMode;
        case ITEM_BIT_DEPTH: return state.bitDepth == 12 ? 1 : 0;
        case ITEM_VIDEO_FORMAT: return state.videoFormat;
        case ITEM_HDR: return state.hdr ? 1 : 0;
        case ITEM_HDR_AUTO: return state.hdrAuto ? 1 : 0;
        case ITEM_HDR_LONG: return int32_t(state.hdrLongUs);
        case ITEM_HDR_SHORT: return int32_t(state.hdrShortUs);
        case ITEM_AE_AUTO: return state.aeAuto ? 1 : 0;
        case ITEM_EXPOSURE: return int32_t(state.exposureUs);
        case ITEM_GAIN: return int32_t(state.gainCode);
        case ITEM_AWB_AUTO: return state.awbAuto ? 1 : 0;
        case ITEM_WB_R: return int32_t(state.wbR);
        case ITEM_WB_B: return int32_t(state.wbB);
        case ITEM_ISP_EV: return state.ispEv10;
        case ITEM_BLC_R: return state.blcR;
        case ITEM_BLC_G: return state.blcG;
        case ITEM_BLC_B: return state.blcB;
        case ITEM_CONTRAST_EN: return state.contrastEnable ? 1 : 0;
        case ITEM_CONTRAST_PRESET: return int32_t(state.contrastPreset + 1);
        case ITEM_GAMMA_EN: return state.gammaEnable ? 1 : 0;
        case ITEM_BPR_EN: return state.bprEnable ? 1 : 0;
        case ITEM_BPR_AUTO: return state.bprAuto ? 1 : 0;
        case ITEM_BPR_STRENGTH: return state.bprStrength;
        default:
            if (id >= ITEM_LUT0 && id <= ITEM_LUT8)
                return state.contrastLut[id - ITEM_LUT0];
            return 0;
    }
}

uint32_t IspExposureMilli(int16_t ev10)
{
    const float ev = float(ev10) / 10.0f;
    int32_t milli = int32_t(1000.0f * std::pow(2.0f, ev) + 0.5f);
    if (milli < 100)
        milli = 100;
    if (milli > 8000)
        milli = 8000;
    return uint32_t(milli);
}

void SendWb()
{
    if (commands != nullptr)
        commands->OnWhiteBalance(state.wbR, state.wbG, state.wbB);
}

void SendContrastLut()
{
    if (commands == nullptr)
        return;
    uint32_t lut[9];
    for (uint8_t i = 0; i < 9; ++i)
        lut[i] = state.contrastLut[i];
    commands->OnContrastLut(lut);
}

void ApplyValue(ItemId id)
{
    if (commands == nullptr)
        return;

    switch (id) {
        case ITEM_OUTPUT:
            commands->OnOutputMode(state.outputMode);
            break;
        case ITEM_BIT_DEPTH:
            commands->OnBitDepth(state.bitDepth);
            break;
        case ITEM_VIDEO_FORMAT:
            commands->OnVideoFormat(state.videoFormat);
            break;
        case ITEM_EXPOSURE:
            commands->OnExposure(state.exposureUs);
            break;
        case ITEM_GAIN:
            commands->OnGain(state.gainCode * 300u);
            break;
        case ITEM_WB_R:
        case ITEM_WB_B:
            SendWb();
            break;
        case ITEM_WB_RESET:
            state.wbR = 1000;
            state.wbB = 1000;
            state.wbG = 1000;
            SendWb();
            break;
        case ITEM_ISP_EV:
            commands->OnIspExposure(IspExposureMilli(state.ispEv10));
            break;
        case ITEM_BLC_CAL:
            state.blcCalibrating = true;
            strcpy(state.blcStatus, "BLC: calibrating...");
            commands->OnBlackLevelCalibrate();
            break;
        case ITEM_BLC_R:
        case ITEM_BLC_G:
        case ITEM_BLC_B:
            commands->OnBlackLevel(state.blcR, state.blcG, state.blcB);
            break;
        case ITEM_BLC_RESET:
            state.blcR = 0;
            state.blcG = 0;
            state.blcB = 0;
            commands->OnBlackLevel(0, 0, 0);
            break;
        case ITEM_CONTRAST_EN:
            commands->OnContrastEnable(state.contrastEnable);
            break;
        case ITEM_CONTRAST_PRESET:
            if (state.contrastPreset >= 0) {
                const uint8_t *lut = ContrastPresets[uint8_t(state.contrastPreset)];
                for (uint8_t i = 0; i < 9; ++i)
                    state.contrastLut[i] = lut[i];
                SendContrastLut();
            }
            break;
        case ITEM_CONTRAST_RESET:
            for (uint8_t i = 0; i < 9; ++i)
                state.contrastLut[i] = 16;
            state.contrastPreset = 0;
            SendContrastLut();
            break;
        case ITEM_GAMMA_EN:
            commands->OnGammaEnable(state.gammaEnable);
            break;
        case ITEM_BPR_EN:
            commands->OnBadPixelEnable(state.bprEnable);
            commands->OnBadPixelStatus();
            break;
        case ITEM_BPR_AUTO:
            commands->OnBadPixelAuto(state.bprAuto);
            commands->OnBadPixelStatus();
            break;
        case ITEM_BPR_STRENGTH:
            if (state.bprAuto) {
                state.bprAuto = false;
                commands->OnBadPixelAuto(false);
            }
            commands->OnBadPixelStrength(state.bprStrength);
            commands->OnBadPixelStatus();
            break;
        default:
            if (id >= ITEM_LUT0 && id <= ITEM_LUT8) {
                state.contrastPreset = -1;
                SendContrastLut();
            } else if (id == ITEM_AE_AUTO || id == ITEM_AWB_AUTO) {
                /* режимы обрабатывает App по state */
            }
            break;
    }
}

void SetItemRaw(ItemId id, int32_t value)
{
    if (id >= ITEM_LUT0 && id <= ITEM_LUT8) {
        value = value < 0 ? 0 : (value > 63 ? 63 : value);
        if (state.contrastLut[id - ITEM_LUT0] == value)
            return;
        state.contrastLut[id - ITEM_LUT0] = uint8_t(value);
        ApplyValue(id);
        return;
    }

    switch (id) {
        case ITEM_OUTPUT:
            value = value < 0 ? 0 : (value > 3 ? 3 : value);
            if (state.outputMode == value)
                return;
            state.outputMode = uint8_t(value);
            break;
        case ITEM_BIT_DEPTH:
            value = value ? 12 : 10;
            if (state.bitDepth == value)
                return;
            state.bitDepth = uint8_t(value);
            break;
        case ITEM_VIDEO_FORMAT:
            value = value ? 1 : 0;
            if (state.videoFormat == value)
                return;
            state.videoFormat = uint8_t(value);
            break;
        case ITEM_HDR:
            if (!hdrSupported_)
                return;
            state.hdr = value != 0;
            ApplyValue(id);
            return;
        case ITEM_HDR_AUTO:
            if (!hdrSupported_)
                return;
            state.hdrAuto = value != 0;
            ApplyValue(id);
            return;
        case ITEM_HDR_LONG:
            if (!hdrSupported_)
                return;
            CLAMP_VALUE(value, 100, 33000);
            if (uint32_t(value) < state.hdrShortUs)
                value = int32_t(state.hdrShortUs);
            if (state.hdrLongUs == uint32_t(value))
                return;
            state.hdrLongUs = uint32_t(value);
            ApplyValue(id);
            return;
        case ITEM_HDR_SHORT:
            if (!hdrSupported_)
                return;
            CLAMP_VALUE(value, 10, 2000);
            if (uint32_t(value) > state.hdrLongUs)
                value = int32_t(state.hdrLongUs);
            if (state.hdrShortUs == uint32_t(value))
                return;
            state.hdrShortUs = uint32_t(value);
            ApplyValue(id);
            return;
        case ITEM_AE_AUTO:
            state.aeAuto = value != 0;
            if (state.aeAuto)
                state.hdr = false;
            ApplyValue(id);
            return;
        case ITEM_EXPOSURE:
            value = value < 10 ? 10 : (value > 33000 ? 33000 : value);
            if (state.exposureUs == uint32_t(value))
                return;
            state.exposureUs = uint32_t(value);
            break;
        case ITEM_GAIN:
            value = value < 0 ? 0 : (value > 100 ? 100 : value);
            if (state.gainCode == uint32_t(value))
                return;
            state.gainCode = uint32_t(value);
            break;
        case ITEM_AWB_AUTO:
            state.awbAuto = value != 0;
            if (state.awbAuto)
                state.hdr = false;
            ApplyValue(id);
            return;
        case ITEM_WB_R:
            value = value < 250 ? 250 : (value > 4000 ? 4000 : value);
            if (state.wbR == uint32_t(value))
                return;
            state.wbR = uint32_t(value);
            break;
        case ITEM_WB_B:
            value = value < 250 ? 250 : (value > 4000 ? 4000 : value);
            if (state.wbB == uint32_t(value))
                return;
            state.wbB = uint32_t(value);
            break;
        case ITEM_ISP_EV:
            value = value < -20 ? -20 : (value > 30 ? 30 : value);
            if (state.ispEv10 == value)
                return;
            state.ispEv10 = value;
            break;
        case ITEM_BLC_R:
            state.blcR = uint8_t(value < 0 ? 0 : (value > 255 ? 255 : value));
            break;
        case ITEM_BLC_G:
            state.blcG = uint8_t(value < 0 ? 0 : (value > 255 ? 255 : value));
            break;
        case ITEM_BLC_B:
            state.blcB = uint8_t(value < 0 ? 0 : (value > 255 ? 255 : value));
            break;
        case ITEM_CONTRAST_EN:
            state.contrastEnable = value != 0;
            break;
        case ITEM_CONTRAST_PRESET: {
            int16_t idx = value;
            if (idx < 0)
                idx = 0;
            if (idx > 7)
                idx = 7;
            const int8_t preset = int8_t(idx - 1);
            if (state.contrastPreset == preset)
                return;
            state.contrastPreset = preset;
            break;
        }
        case ITEM_GAMMA_EN:
            state.gammaEnable = value != 0;
            break;
        case ITEM_BPR_EN:
            state.bprEnable = value != 0;
            break;
        case ITEM_BPR_AUTO:
            state.bprAuto = value != 0;
            break;
        case ITEM_BPR_STRENGTH:
            value = value < 0 ? 0 : (value > 7 ? 7 : value);
            if (state.bprStrength == value && !state.bprAuto)
                return;
            state.bprStrength = uint8_t(value);
            break;
        default:
            return;
    }
    ApplyValue(id);
}

void FillRect(uint32_t *fb, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color)
{
    if (w <= 0 || h <= 0)
        return;
    x += drawOffsetX_;
    if (x < 0) {
        w += x;
        x = 0;
    }
    if (y < 0) {
        h += y;
        y = 0;
    }
    if (x + w > int32_t(Display::Width))
        w = int32_t(Display::Width) - x;
    if (y + h > int32_t(Display::Height))
        h = int32_t(Display::Height) - y;
    for (int32_t row = 0; row < h; ++row) {
        uint32_t *line = fb + uint32_t(y + row) * Display::Width + uint32_t(x);
        for (int32_t col = 0; col < w; ++col)
            line[col] = color;
    }
}

void DrawFrame(uint32_t *fb, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t fill,
               uint32_t border)
{
    FillRect(fb, x, y, w, h, border);
    FillRect(fb, x + 1, y + 1, w - 2, h - 2, fill);
}

void DrawGlyph(uint32_t *fb, int32_t x, int32_t y, char c, uint32_t color, uint8_t scale)
{
    uint8_t code = uint8_t(c);
    if (code < Font5x8::FirstChar || code > Font5x8::LastChar)
        code = '?';
    const uint8_t *glyph = Font5x8::Data[code - Font5x8::FirstChar];

    for (uint8_t row = 0; row < Font5x8::GlyphHeight; ++row) {
        const uint8_t bits = glyph[row];
        for (uint8_t col = 0; col < Font5x8::GlyphWidth; ++col) {
            if ((bits & (1u << (7u - col))) == 0)
                continue;
            FillRect(fb, x + int32_t(col) * scale, y + int32_t(row) * scale, scale, scale, color);
        }
    }
}

int32_t TextWidth(const char *text, uint8_t scale)
{
    const int32_t len = int32_t(strlen(text));
    if (len == 0)
        return 0;
    return len * (Font5x8::GlyphWidth + 1u) * scale - scale;
}

void DrawText(uint32_t *fb, int32_t x, int32_t y, const char *text, uint32_t color, uint8_t scale)
{
    const int32_t advance = int32_t(Font5x8::GlyphWidth + 1u) * scale;
    for (; *text != '\0'; ++text, x += advance)
        DrawGlyph(fb, x, y, *text, color, scale);
}

void DrawTextRight(uint32_t *fb, int32_t rightX, int32_t y, const char *text, uint32_t color,
                   uint8_t scale)
{
    DrawText(fb, rightX - TextWidth(text, scale), y, text, color, scale);
}

void DrawTextCentered(uint32_t *fb, int32_t centerX, int32_t y, const char *text, uint32_t color,
                      uint8_t scale)
{
    DrawText(fb, centerX - TextWidth(text, scale) / 2, y, text, color, scale);
}

void FormatItemValue(const ItemDef &def, char *out)
{
    switch (def.id) {
        case ITEM_OUTPUT:
            strcpy(out, OutputOptions[state.outputMode]);
            return;
        case ITEM_BIT_DEPTH:
            strcpy(out, BitOptions[state.bitDepth == 12 ? 1 : 0]);
            return;
        case ITEM_VIDEO_FORMAT:
            strcpy(out, FormatOptions[state.videoFormat ? 1 : 0]);
            return;
        case ITEM_EXPOSURE:
            FormatUnsigned(out, state.exposureUs);
            strcat(out, " us");
            return;
        case ITEM_GAIN:
            FormatFixed(out, int32_t(state.gainCode) * 3, 1, " dB");
            return;
        case ITEM_WB_R:
            FormatFixed(out, int32_t(state.wbR), 2, " x");
            return;
        case ITEM_WB_B:
            FormatFixed(out, int32_t(state.wbB), 2, " x");
            return;
        case ITEM_ISP_EV:
            FormatFixed(out, state.ispEv10, 1, " EV");
            if (out[0] != '-') {
                memmove(out + 1, out, strlen(out) + 1);
                out[0] = '+';
            }
            return;
        case ITEM_BLC_R:
            FormatUnsigned(out, state.blcR);
            return;
        case ITEM_BLC_G:
            FormatUnsigned(out, state.blcG);
            return;
        case ITEM_BLC_B:
            FormatUnsigned(out, state.blcB);
            return;
        case ITEM_CONTRAST_PRESET: {
            int idx = int(state.contrastPreset) + 1;
            if (idx < 0 || idx > 7)
                idx = 0;
            strcpy(out, PresetOptions[idx]);
            return;
        }
        case ITEM_HDR_LONG:
            FormatUnsigned(out, state.hdrLongUs);
            strcat(out, " us");
            return;
        case ITEM_HDR_SHORT:
            FormatUnsigned(out, state.hdrShortUs);
            strcat(out, " us");
            return;
        case ITEM_BPR_STRENGTH:
            FormatUnsigned(out, state.bprStrength);
            return;
        default:
            if (def.id >= ITEM_LUT0 && def.id <= ITEM_LUT8) {
                FormatUnsigned(out, state.contrastLut[def.id - ITEM_LUT0]);
                return;
            }
            out[0] = '\0';
            return;
    }
}

void DrawSlider(uint32_t *fb, int32_t x, int32_t yTop, int32_t w, int32_t value, int32_t min,
                int32_t max, const char *valueText, uint32_t fillColor, Rect &ctrl)
{
    const int32_t trackH = 6;
    const int32_t trackY = yTop + 28;
    const int32_t trackW = w;
    FillRect(fb, x, trackY, trackW, trackH, ColorControl);
    const int32_t span = max - min;
    int32_t frac = span > 0 ? value - min : 0;
    if (frac < 0)
        frac = 0;
    if (frac > span)
        frac = span;
    const int32_t pos = span > 0 ? x + frac * (trackW - 1) / span : x;
    FillRect(fb, x, trackY, pos - x + 1, trackH, fillColor);
    DrawFrame(fb, pos - 4, trackY - 4, 9, trackH + 8, ColorValue, fillColor);

    DrawTextRight(fb, x + w, yTop + 3, valueText, ColorValue, 2);

    ctrl.x = int16_t(x - 6);
    ctrl.y = int16_t(trackY - 8);
    ctrl.w = int16_t(trackW + 12);
    ctrl.h = int16_t(trackH + 16);
}

uint8_t HeightFor(ItemKind kind)
{
    switch (kind) {
        case ItemKind::Header: return 26;
        case ItemKind::Toggle: return 28;
        case ItemKind::Choice: return 30;
        case ItemKind::Button: return 30;
        case ItemKind::Status: return 22;
        case ItemKind::Slider: return 42;
        case ItemKind::CompactSlider: return 27;
    }
    return 24;
}

void SetSliderFromX(ItemId id, int x)
{
    const Layout &lay = layouts_[id];
    const ItemDef &def = Items[id];
    const int32_t span = int32_t(def.max) - int32_t(def.min);
    if (span <= 0 || lay.ctrl.w <= 0)
        return;
    const int32_t trackX = lay.ctrl.x + 6;
    const int32_t trackW = lay.ctrl.w - 12;
    int32_t rel = x - trackX;
    if (rel < 0)
        rel = 0;
    if (rel > trackW - 1)
        rel = trackW - 1;
    const int32_t value = def.min + (rel * span + (trackW - 1) / 2) / (trackW - 1);
    const int32_t old = DefValue(id);
    SetItemRaw(id, value);
    if (DefValue(id) != old)
        RenderMenu();
}

void UpdateScroll(int32_t py)
{
    const int32_t maxScroll = totalHeight_ > int32_t(Display::Height)
                                  ? totalHeight_ - int32_t(Display::Height)
                                  : 0;
    int32_t next = dragStartScroll_ - (py - dragStartY_);
    if (next < 0)
        next = 0;
    if (next > maxScroll)
        next = maxScroll;
    if (next != scrollY_) {
        scrollY_ = next;
        RenderMenu();
    }
}

void BeginScroll(uint16_t py)
{
    dragMode_ = DragMode::Scroll;
    dragStartY_ = int16_t(py);
    dragStartScroll_ = scrollY_;
}

bool InMenuTab(uint16_t px, uint16_t py)
{
    const int32_t tabX = int32_t(MenuWidth) - menuOffset_;
    const int32_t tabY = (int32_t(Display::Height) - MenuTabHeight) / 2;
    return px >= tabX - MenuTabHitPadding && px < tabX + MenuTabWidth + MenuTabHitPadding &&
           py >= tabY - MenuTabHitPadding && py < tabY + MenuTabHeight + MenuTabHitPadding;
}

void HandlePress(uint16_t px, uint16_t py)
{
    pressX_ = int16_t(px);
    pressY_ = int16_t(py);
    pendingItem_ = ITEM_COUNT;

    if (InMenuTab(px, py)) {
        menuHidden_ = !menuHidden_;
        menuAnimLastMs_ = HAL_GetTick();
        dragMode_ = DragMode::MenuTab;
        return;
    }

    if (menuOffset_ != 0)
        return;

    if (px >= MenuWidth)
        return;

    for (uint32_t i = 0; i < ItemCount; ++i) {
        const ItemDef &def = Items[i];
        const Layout &lay = layouts_[i];
        if (lay.row.h == 0 || py < lay.row.y || py >= lay.row.y + lay.row.h)
            continue;

        if (def.kind == ItemKind::Slider || def.kind == ItemKind::CompactSlider) {
            if (px >= lay.ctrl.x && px < lay.ctrl.x + lay.ctrl.w && py >= lay.ctrl.y &&
                py < lay.ctrl.y + lay.ctrl.h) {
                dragMode_ = DragMode::PendingSlider;
                pendingItem_ = def.id;
                return;
            }
            BeginScroll(py);
            return;
        } else if (def.kind == ItemKind::Choice) {
            if (px >= lay.ctrl.x && px < lay.ctrl.x + lay.ctrl.w) {
                dragMode_ = DragMode::PendingTap;
                pendingItem_ = def.id;
                return;
            }
            BeginScroll(py);
            return;
        } else if (def.kind == ItemKind::Toggle || def.kind == ItemKind::Button) {
            dragMode_ = DragMode::PendingTap;
            pendingItem_ = def.id;
            return;
        }
        /* Header/Status — сразу прокрутка. */
        BeginScroll(py);
        return;
    }

    BeginScroll(py);
}

void HandleMove(uint16_t px, uint16_t py)
{
    const int32_t dx = int32_t(px) - pressX_;
    const int32_t dy = int32_t(py) - pressY_;
    const int32_t absDx = dx < 0 ? -dx : dx;
    const int32_t absDy = dy < 0 ? -dy : dy;

    if (dragMode_ == DragMode::PendingSlider) {
        /* Вертикальный свайп — прокрутка, горизонтальный — ползунок. */
        if (absDy > absDx && absDy >= 8) {
            BeginScroll(pressY_);
            UpdateScroll(py);
        } else if (absDx >= 4) {
            dragMode_ = DragMode::Slider;
            activeSlider_ = pendingItem_;
            SetSliderFromX(activeSlider_, px);
        }
    } else if (dragMode_ == DragMode::PendingTap) {
        if (absDx >= 10 || absDy >= 10) {
            BeginScroll(pressY_);
            UpdateScroll(py);
            pendingItem_ = ITEM_COUNT;
        }
    } else if (dragMode_ == DragMode::Slider) {
        SetSliderFromX(activeSlider_, px);
    } else if (dragMode_ == DragMode::Scroll) {
        UpdateScroll(py);
    }
}

void HandleRelease()
{
    if (dragMode_ == DragMode::PendingTap && pendingItem_ < ITEM_COUNT) {
        const ItemDef &def = Items[pendingItem_];
        if (def.kind == ItemKind::Toggle) {
            SetItemRaw(def.id, DefValue(def.id) ? 0 : 1);
            RenderMenu();
        } else if (def.kind == ItemKind::Button) {
            if (!(def.id == ITEM_BLC_CAL && state.blcCalibrating)) {
                ApplyValue(def.id);
                RenderMenu();
            }
        } else if (def.kind == ItemKind::Choice) {
            const Layout &lay = layouts_[pendingItem_];
            const int32_t mid = lay.ctrl.x + lay.ctrl.w / 2;
            int32_t value = DefValue(def.id);
            value += (pressX_ < mid) ? -1 : 1;
            const uint8_t count = def.optionCount;
            if (value < 0)
                value = int32_t(count - 1);
            if (value >= count)
                value = 0;
            SetItemRaw(def.id, value);
            RenderMenu();
        }
    } else if (dragMode_ == DragMode::PendingSlider && pendingItem_ < ITEM_COUNT) {
        /* Короткий тап по дорожке — установить значение в точку нажатия. */
        SetSliderFromX(pendingItem_, pressX_);
    }

    pendingItem_ = ITEM_COUNT;
    dragMode_ = DragMode::None;
    activeSlider_ = ITEM_COUNT;
}

void RenderItem(uint32_t *fb, const ItemDef &def, int32_t y, uint8_t h, uint32_t index)
{
    Layout &lay = layouts_[index];
    lay = {};
    lay.row = {0, int16_t(y), int16_t(MenuWidth), int16_t(h)};

    const bool visible = (y + h > 0) && (y < int32_t(Display::Height));
    if (!visible) {
        /* Невидимые строки всё равно должны иметь корректные ctrl-координаты
           на случай частичного попадания при скролле. */
        lay.ctrl = {0, int16_t(y), 0, 0};
        return;
    }

    const int32_t x = 12;
    const int32_t w = int32_t(MenuWidth) - 24;

    if (def.kind == ItemKind::Header) {
        FillRect(fb, 0, y, MenuWidth, h, ColorPanel);
        DrawText(fb, x, y + 5, def.label, ColorHeader, 2);
        FillRect(fb, x, y + h - 3, w, 1, 0xFF404040);
        return;
    }

    FillRect(fb, 0, y, MenuWidth, h, ColorRow);

    char valueText[24];
    FormatItemValue(def, valueText);

    switch (def.kind) {
        case ItemKind::Toggle: {
            DrawText(fb, x, y + 6, def.label, ColorLabel, 2);
            const int32_t boxX = int32_t(MenuWidth) - 36;
            const int32_t boxY = y + 3;
            DrawFrame(fb, boxX, boxY, 24, 22, ColorControl, ColorControlBorder);
            if (DefValue(def.id)) {
                FillRect(fb, boxX + 5, boxY + 5, 14, 12, ColorOn);
            }
            lay.ctrl = {int16_t(0), int16_t(y), int16_t(MenuWidth), int16_t(h)};
            break;
        }
        case ItemKind::Choice: {
            DrawText(fb, x, y + 7, def.label, ColorLabel, 2);
            const int32_t leftX = int32_t(MenuWidth) - 200;
            const int32_t valueX = int32_t(MenuWidth) - 170;
            const int32_t valueW = 120;
            const int32_t rightX = int32_t(MenuWidth) - 48;
            DrawFrame(fb, leftX, y + 4, 28, 22, ColorControl, ColorControlBorder);
            DrawTextCentered(fb, leftX + 14, y + 7, "<", ColorValue, 2);
            DrawFrame(fb, valueX, y + 4, valueW, 22, ColorControl, ColorControlBorder);
            const uint8_t scale = TextWidth(valueText, 2) <= valueW - 6 ? 2 : 1;
            DrawTextCentered(fb, valueX + valueW / 2, y + (scale == 2 ? 7 : 10), valueText,
                             ColorValue, scale);
            DrawFrame(fb, rightX, y + 4, 28, 22, ColorControl, ColorControlBorder);
            DrawTextCentered(fb, rightX + 14, y + 7, ">", ColorValue, 2);
            lay.ctrl = {int16_t(leftX), int16_t(y), int16_t(rightX + 28 - leftX), int16_t(h)};
            break;
        }
        case ItemKind::Button: {
            const bool disabled = (def.id == ITEM_BLC_CAL && state.blcCalibrating);
            const uint32_t fill = disabled ? ColorControl : ColorButton;
            const uint32_t border = disabled ? ColorControlBorder : ColorButtonBorder;
            DrawFrame(fb, x, y + 3, w, h - 6, fill, border);
            DrawTextCentered(fb, int32_t(MenuWidth) / 2, y + (h - 16) / 2, def.label,
                             disabled ? ColorMuted : ColorValue, 2);
            lay.ctrl = {int16_t(0), int16_t(y), int16_t(MenuWidth), int16_t(h)};
            break;
        }
        case ItemKind::Status: {
            if (def.id == ITEM_BLC_STATUS) {
                DrawText(fb, x, y + 3, state.blcStatus, ColorLabel, 2);
            } else if (def.id == ITEM_BPR_STATUS) {
                DrawText(fb, x, y + 3, "BADCNT", ColorLabel, 2);
                char count[16];
                FormatUnsigned(count, state.badcnt);
                DrawTextRight(fb, int32_t(MenuWidth) - 12, y + 3, count, ColorValue, 2);
            }
            break;
        }
        case ItemKind::Slider: {
            DrawText(fb, x, y + 2, def.label, ColorLabel, 2);
            Rect ctrl;
            DrawSlider(fb, x, y, w, DefValue(def.id), def.min, def.max, valueText, ColorAccent,
                       ctrl);
            lay.ctrl = ctrl;
            break;
        }
        case ItemKind::CompactSlider: {
            DrawText(fb, x, y + 5, def.label, ColorLabel, 2);
            const int32_t trackX = 82;
            const int32_t trackW = 190;
            const int32_t valRight = int32_t(MenuWidth) - 12;
            FillRect(fb, trackX, y + 10, trackW, 6, ColorControl);
            const int32_t span = int32_t(def.max) - int32_t(def.min);
            int32_t frac = DefValue(def.id) - def.min;
            if (frac < 0)
                frac = 0;
            if (frac > span)
                frac = span;
            const int32_t pos = span > 0 ? trackX + frac * (trackW - 1) / span : trackX;
            FillRect(fb, trackX, y + 10, pos - trackX + 1, 6, ColorAccent);
            DrawFrame(fb, pos - 3, y + 6, 7, 14, ColorValue, ColorAccent);
            DrawTextRight(fb, valRight, y + 5, valueText, ColorValue, 2);
            lay.ctrl = {int16_t(trackX - 6), int16_t(y + 2), int16_t(trackW + 12), int16_t(18)};
            break;
        }
        default:
            break;
    }
}

void RenderMenu()
{
    uint32_t *fb = reinterpret_cast<uint32_t *>(Display::OverlayBackBuffer());
    drawOffsetX_ = 0;
    for (uint32_t rowIdx = 0; rowIdx < Display::Height; ++rowIdx)
        memset(fb + rowIdx * Display::Width, 0, OverlayClearWidth * sizeof(uint32_t));
    for (uint32_t rowIdx = 0; rowIdx < StatusClearHeight; ++rowIdx)
        memset(fb + rowIdx * Display::Width + (Display::Width - StatusClearWidth), 0,
               StatusClearWidth * sizeof(uint32_t));

    if (menuOffset_ < int32_t(MenuWidth)) {
        int32_t total = 0;
        for (uint32_t i = 0; i < ItemCount; ++i) {
            if (!IsItemVisible(Items[i].id)) {
                layouts_[i] = {};
                continue;
            }
            total += HeightFor(Items[i].kind);
        }
        totalHeight_ = total;

        const int32_t maxScroll = totalHeight_ > int32_t(Display::Height)
                                      ? totalHeight_ - int32_t(Display::Height)
                                      : 0;
        if (scrollY_ < 0)
            scrollY_ = 0;
        if (scrollY_ > maxScroll)
            scrollY_ = maxScroll;

        drawOffsetX_ = -menuOffset_;
        FillRect(fb, 0, 0, MenuWidth, Display::Height, ColorPanel);

        int32_t y = -scrollY_;
        for (uint32_t i = 0; i < ItemCount; ++i) {
            if (!IsItemVisible(Items[i].id)) {
                layouts_[i] = {};
                continue;
            }
            const uint8_t h = HeightFor(Items[i].kind);
            RenderItem(fb, Items[i], y, h, i);
            y += h;
        }

        /* Полоса прокрутки. */
        if (totalHeight_ > int32_t(Display::Height)) {
            const int32_t trackH = int32_t(Display::Height) - 8;
            const int32_t thumbH = trackH * int32_t(Display::Height) / totalHeight_;
            const int32_t thumbY = 4 + (trackH - thumbH) * scrollY_ / maxScroll;
            FillRect(fb, int32_t(MenuWidth) - 5, 4, 3, trackH, 0xFF303030);
            FillRect(fb, int32_t(MenuWidth) - 5, thumbY, 3, thumbH, 0xFF9A9A9A);
        }
        drawOffsetX_ = 0;
    }

    /* Кнопка-язычок меню: видна всегда, двигается вместе с панелью. */
    const int32_t tabX = int32_t(MenuWidth) - menuOffset_;
    const int32_t tabY = (int32_t(Display::Height) - MenuTabHeight) / 2;
    DrawFrame(fb, tabX, tabY, MenuTabWidth, MenuTabHeight, ColorButton, ColorButtonBorder);
    DrawTextCentered(fb, tabX + MenuTabWidth / 2, tabY + (MenuTabHeight - 16) / 2,
                     menuHidden_ ? ">" : "<", ColorValue, 2);

    /* Сенсор и FPS справа сверху экрана. */
    char statusText[32];
    strcpy(statusText, sensorName_);
    strcat(statusText, "  FPS ");
    FormatUnsigned(statusText + strlen(statusText), displayFps_);
    if (state.hdr) {
        strcat(statusText, "/");
        FormatUnsigned(statusText + strlen(statusText), sensorFps_);
        strcat(statusText, " M");
        FormatUnsigned(statusText + strlen(statusText), hdrMergeMs_);
        strcat(statusText, " D");
        FormatUnsigned(statusText + strlen(statusText), hdrDmaMs_);
        strcat(statusText, " C");
        FormatUnsigned(statusText + strlen(statusText), hdrCpuMs_);
    }
    const int32_t statusW = TextWidth(statusText, 2);
    const int32_t statusX = int32_t(Display::Width) - statusW - 8;
    const int32_t statusY = 8;
    FillRect(fb, statusX - 4, statusY - 3, statusW + 8, 22, 0xA0000000);
    DrawText(fb, statusX, statusY, statusText, ColorValue, 2);

    Display::PresentOverlay();
}

void UpdateMenuAnimation(uint32_t now)
{
    const int32_t target = menuHidden_ ? int32_t(MenuWidth) : 0;
    if (menuOffset_ == target)
        return;
    if (now - menuAnimLastMs_ < uint32_t(MenuAnimIntervalMs))
        return;
    menuAnimLastMs_ = now;

    if (menuOffset_ < target) {
        menuOffset_ += MenuAnimStepPx;
        if (menuOffset_ > target)
            menuOffset_ = target;
    } else {
        menuOffset_ -= MenuAnimStepPx;
        if (menuOffset_ < target)
            menuOffset_ = target;
    }
    RenderMenu();
}

} // namespace

bool Ui::Init(CameraCommandHandler &cmd)
{
    commands = &cmd;
    state = UiState{};
    scrollY_ = 0;
    menuHidden_ = false;
    menuOffset_ = 0;
    menuAnimLastMs_ = 0;
    dragMode_ = DragMode::None;
    touchPressed_ = false;
    lastTouchPollMs_ = 0;
    fpsInitialized_ = false;
    RenderMenu();
    return true;
}

UiState &Ui::State()
{
    return state;
}

void Ui::Update(uint32_t displayFps, uint32_t sensorFps, uint32_t encodedFps)
{
    const bool changed = !fpsInitialized_ || displayFps != displayFps_ || sensorFps != sensorFps_ ||
                         encodedFps != encodedFps_;
    displayFps_ = displayFps;
    sensorFps_ = sensorFps;
    encodedFps_ = encodedFps;
    fpsInitialized_ = true;
    if (changed)
        RenderMenu();
}

void Ui::PollTouch()
{
    const uint32_t now = HAL_GetTick();
    UpdateMenuAnimation(now);
    if (now - lastTouchPollMs_ < 15)
        return;
    lastTouchPollMs_ = now;

    Touch::Point point;
    if (!Touch::Poll(point))
        return;

    if (point.pressed && !touchPressed_) {
        touchPressed_ = true;
        dragMode_ = DragMode::None;
        activeSlider_ = ITEM_COUNT;
        HandlePress(point.x, point.y);
    } else if (point.pressed && touchPressed_) {
        HandleMove(point.x, point.y);
    } else if (!point.pressed && touchPressed_) {
        touchPressed_ = false;
        HandleRelease();
    }
}

void Ui::SetAutoExposure(uint32_t exposureUs, uint32_t gainCode)
{
    if (state.exposureUs == exposureUs && state.gainCode == gainCode)
        return;
    state.exposureUs = exposureUs;
    state.gainCode = gainCode;
    RenderMenu();
}

void Ui::SetAutoHdrExposure(uint32_t longUs, uint32_t shortUs)
{
    if (state.hdrLongUs == longUs && state.hdrShortUs == shortUs)
        return;
    state.hdrLongUs = longUs;
    state.hdrShortUs = shortUs;
    RenderMenu();
}

void Ui::SetAutoWhiteBalance(uint32_t rMilli, uint32_t bMilli)
{
    if (state.wbR == rMilli && state.wbB == bMilli)
        return;
    state.wbR = rMilli;
    state.wbB = bMilli;
    RenderMenu();
}

void Ui::SetBlcResult(bool ok, uint8_t r, uint8_t g, uint8_t b)
{
    state.blcCalibrating = false;
    if (ok) {
        state.blcR = r;
        state.blcG = g;
        state.blcB = b;
        state.blcStatus[0] = '\0';
        strcpy(state.blcStatus, "BLC OK: ");
        char num[8];
        FormatUnsigned(num, r);
        strcat(state.blcStatus, num);
        strcat(state.blcStatus, "/");
        FormatUnsigned(num, g);
        strcat(state.blcStatus, num);
        strcat(state.blcStatus, "/");
        FormatUnsigned(num, b);
        strcat(state.blcStatus, num);
    } else {
        strcpy(state.blcStatus, "BLC fail: dark frame needed");
    }
    RenderMenu();
}

void Ui::SetSensorName(const char *name)
{
    if (name == nullptr) {
        strcpy(sensorName_, "NO CAMERA");
    } else {
        strncpy(sensorName_, name, sizeof(sensorName_) - 1);
        sensorName_[sizeof(sensorName_) - 1] = '\0';
    }
    RenderMenu();
}

void Ui::SetHdrSupported(bool supported)
{
    hdrSupported_ = supported;
    if (!hdrSupported_)
        state.hdr = false;
    RenderMenu();
}

void Ui::SetHdrTiming(uint32_t mergeMs, uint32_t encodeMs)
{
    hdrMergeMs_ = mergeMs;
    hdrEncodeMs_ = encodeMs;
}

void Ui::SetHdrDetailTiming(uint32_t dmaMs, uint32_t cpuMs)
{
    hdrDmaMs_ = dmaMs;
    hdrCpuMs_ = cpuMs;
}

void Ui::SetBadPixelStatus(uint8_t flags, uint8_t strength, uint16_t badcnt)
{
    const bool enabled = (flags & 0x1u) != 0;
    const bool autoMode = (flags & 0x2u) != 0;
    const bool changed = state.bprEnable != enabled || state.bprAuto != autoMode ||
                         state.bprStrength != strength || state.badcnt != badcnt;
    state.bprEnable = enabled;
    state.bprAuto = autoMode;
    if (strength <= 7)
        state.bprStrength = strength;
    state.badcnt = badcnt;
    if (changed)
        RenderMenu();
}

void Ui::NotifyConfigChanged()
{
    /* после перенастройки пайплайна обновим картинку меню */
    RenderMenu();
}
