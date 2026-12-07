#include "ui.hpp"
#include "display.hpp"
#include "p_ltdc.hpp"
#include <cstring>

namespace {

constexpr uint32_t Width = Display::OverlayWidth;
constexpr uint32_t Height = Display::OverlayHeight;

constexpr uint16_t Rgb565(uint8_t r, uint8_t g, uint8_t b)
{
    return uint16_t(((r & 0xF8u) << 8) | ((g & 0xFCu) << 3) | (b >> 3));
}

constexpr uint16_t ColorBorder = Rgb565(60, 150, 255);
constexpr uint16_t ColorLabel = Rgb565(180, 180, 180);
constexpr uint16_t ColorDisplay = Rgb565(255, 255, 255);
constexpr uint16_t ColorSensor = Rgb565(102, 255, 136);
constexpr uint16_t ColorEncoded = Rgb565(255, 200, 80);

constexpr uint32_t GlyphWidth = 5;
constexpr uint32_t GlyphHeight = 7;
constexpr uint32_t Scale = 3;
constexpr uint32_t Advance = (GlyphWidth + 1) * Scale;

struct Glyph {
    char c;
    uint8_t rows[GlyphHeight];
};

constexpr Glyph Font[] = {
    {' ', {0, 0, 0, 0, 0, 0, 0}},
    {'0', {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}},
    {'1', {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}},
    {'2', {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F}},
    {'3', {0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E}},
    {'4', {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}},
    {'5', {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E}},
    {'6', {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}},
    {'7', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}},
    {'8', {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}},
    {'9', {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C}},
    {'A', {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}},
    {'C', {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E}},
    {'D', {0x1E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1E}},
    {'E', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F}},
    {'F', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10}},
    {'L', {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F}},
    {'M', {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11}},
    {'N', {0x11, 0x19, 0x19, 0x15, 0x13, 0x13, 0x11}},
    {'P', {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10}},
    {'S', {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E}},
};

const Glyph *FindGlyph(char c)
{
    for (const auto &glyph : Font) {
        if (glyph.c == c)
            return &glyph;
    }
    return &Font[0];
}

void DrawGlyph(uint16_t *buf, int32_t x, int32_t y, char c, uint16_t color)
{
    const Glyph *glyph = FindGlyph(c);

    for (uint32_t row = 0; row < GlyphHeight; ++row) {
        for (uint32_t col = 0; col < GlyphWidth; ++col) {
            if ((glyph->rows[row] & (1u << (GlyphWidth - 1u - col))) == 0)
                continue;

            for (uint32_t dy = 0; dy < Scale; ++dy) {
                for (uint32_t dx = 0; dx < Scale; ++dx) {
                    const int32_t px = x + int32_t(col * Scale + dx);
                    const int32_t py = y + int32_t(row * Scale + dy);
                    if (px >= 0 && px < int32_t(Width) && py >= 0 && py < int32_t(Height))
                        buf[uint32_t(py) * Width + uint32_t(px)] = color;
                }
            }
        }
    }
}

void DrawText(uint16_t *buf, int32_t x, int32_t y, const char *text, uint16_t color)
{
    for (; *text != '\0'; ++text, x += int32_t(Advance))
        DrawGlyph(buf, x, y, *text, color);
}

void DrawNumber(uint16_t *buf, int32_t rightX, int32_t y, uint32_t value, uint16_t color)
{
    if (value > 999)
        value = 999;

    char text[4];
    uint32_t length = 0;
    do {
        text[length++] = char('0' + (value % 10u));
        value /= 10u;
    } while (value != 0);

    for (uint32_t i = 0; i < length / 2u; ++i) {
        const char tmp = text[i];
        text[i] = text[length - 1u - i];
        text[length - 1u - i] = tmp;
    }
    text[length] = '\0';

    DrawText(buf, rightX - int32_t(length * Advance - Scale), y, text, color);
}

void DrawBorder(uint16_t *buf)
{
    for (uint32_t x = 0; x < Width; ++x) {
        buf[x] = ColorBorder;
        buf[(Height - 1u) * Width + x] = ColorBorder;
    }
    for (uint32_t y = 0; y < Height; ++y) {
        buf[y * Width] = ColorBorder;
        buf[y * Width + Width - 1u] = ColorBorder;
    }
}

void Render(uint16_t *buf, uint32_t displayFps, uint32_t sensorFps, uint32_t encodedFps)
{
    memset(buf, 0, Width * Height * sizeof(uint16_t));
    DrawBorder(buf);

    DrawText(buf, 12, 4, "FPS", ColorBorder);

    DrawText(buf, 12, 28, "LCD", ColorLabel);
    DrawNumber(buf, int32_t(Width) - 12, 28, displayFps, ColorDisplay);

    DrawText(buf, 12, 56, "CAM", ColorLabel);
    DrawNumber(buf, int32_t(Width) - 12, 56, sensorFps, ColorSensor);

    DrawText(buf, 12, 84, "ENC", ColorLabel);
    DrawNumber(buf, int32_t(Width) - 12, 84, encodedFps, ColorEncoded);
}

} // namespace

bool Ui::Init()
{
    uint16_t *front = reinterpret_cast<uint16_t *>(Display::OverlayBuffer(0));
    Render(front, 0, 0, 0);
    return PLtdc::SetLayerAddress(1, uint32_t(uintptr_t(front)), false) && PLtdc::Reload();
}

void Ui::Update(uint32_t displayFps, uint32_t sensorFps, uint32_t encodedFps)
{
    static uint32_t lastDisplay = 0xFFFFFFFFu;
    static uint32_t lastSensor = 0xFFFFFFFFu;
    static uint32_t lastEncoded = 0xFFFFFFFFu;
    static uint32_t frontIndex = 0;

    if (displayFps == lastDisplay && sensorFps == lastSensor && encodedFps == lastEncoded)
        return;

    lastDisplay = displayFps;
    lastSensor = sensorFps;
    lastEncoded = encodedFps;

    const uint32_t backIndex = frontIndex ^ 1u;
    uint16_t *back = reinterpret_cast<uint16_t *>(Display::OverlayBuffer(backIndex));

    Render(back, displayFps, sensorFps, encodedFps);

    PLtdc::SetLayerAddress(1, uint32_t(uintptr_t(back)), false);
    PLtdc::Reload();

    frontIndex = backIndex;
}
