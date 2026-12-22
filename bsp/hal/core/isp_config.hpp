#pragma once
#include <cstdint>

struct IspTypes
{
    enum class Inp : uint8_t { Rggb, Grbg, Gbrg, Bggr };
    enum class Out : uint8_t { Rgb565, Rgb888, Yuv422, Yuv420 };

    struct ShiftMult
    {
        uint8_t mult = 0;
        uint8_t shift = 0;

        constexpr ShiftMult() = default;
        constexpr ShiftMult(uint8_t mult, uint8_t shift) : mult(mult), shift(shift) {}
    };

    struct WBGain
    {
        uint32_t red = 1000;
        uint32_t green = 1000;
        uint32_t blue = 1000;

        constexpr WBGain() = default;
        constexpr WBGain(uint32_t red, uint32_t green, uint32_t blue)
            : red(red), green(green), blue(blue)
        {
        }
    };

    struct BlackLevel
    {
        uint8_t red = 0;
        uint8_t green = 0;
        uint8_t blue = 0;

        constexpr BlackLevel() = default;
        constexpr BlackLevel(uint8_t red, uint8_t green, uint8_t blue)
            : red(red), green(green), blue(blue)
        {
        }
    };

    struct Contrast
    {
        uint8_t lum[9] = {16, 16, 16, 16, 16, 16, 16, 16, 16};
        constexpr Contrast() = default;
    };

    struct CropSize
    {
        uint32_t hStart = 0;
        uint32_t vStart = 0;
        uint32_t hSize = 0;
        uint32_t vSize = 0;

        constexpr CropSize() = default;
        constexpr CropSize(uint32_t hStart, uint32_t vStart, uint32_t hSize, uint32_t vSize)
            : hStart(hStart), vStart(vStart), hSize(hSize), vSize(vSize)
        {
        }
    };

    struct DownSize
    {
        uint32_t hInp = 0;
        uint32_t vInp = 0;
        uint32_t hOut = 0;
        uint32_t vOut = 0;

        constexpr DownSize() = default;
        constexpr DownSize(uint32_t hInp, uint32_t vInp, uint32_t hOut, uint32_t vOut)
            : hInp(hInp), vInp(vInp), hOut(hOut), vOut(vOut)
        {
        }
    };

    struct BadPixel
    {
        uint8_t strength = 3;
        bool enabled = true;

        constexpr BadPixel() = default;
        constexpr BadPixel(uint8_t strength, bool enabled = true)
            : strength(strength), enabled(enabled)
        {
        }
    };

    struct Config
    {
        uint16_t wInp = 0;
        uint16_t hInp = 0;
        uint32_t wOut = 0;
        uint32_t hOut = 0;
        uint8_t bits = 10;
        Inp inp = Inp::Rggb;
        Out fmt = Out::Yuv420;
        WBGain wb;
        uint32_t exposure = 1000;
        BlackLevel blackLevel;
        Contrast contrast;
        bool contrastEnabled = false;
        bool gammaEnabled = false;
        BadPixel badPixel;
        CropSize cs;
        DownSize ds;

        constexpr Config() = default;
        constexpr Config(const Config &base, uint16_t wInp, uint16_t hInp, uint32_t wOut,
                         uint32_t hOut, Out fmt, CropSize cs, DownSize ds)
            : Config(base)
        {
            this->wInp = wInp;
            this->hInp = hInp;
            this->wOut = wOut;
            this->hOut = hOut;
            this->fmt = fmt;
            this->cs = cs;
            this->ds = ds;
        }
    };

    struct RawFrame
    {
        const uint8_t *data = nullptr;
        uint32_t size = 0;

        constexpr RawFrame() = default;
        constexpr RawFrame(const uint8_t *data, uint32_t size) : data(data), size(size) {}
    };

    struct ProcessedFrame
    {
        const uint8_t *data = nullptr;
        uint32_t size = 0;

        constexpr ProcessedFrame() = default;
        constexpr ProcessedFrame(const uint8_t *data, uint32_t size) : data(data), size(size) {}
    };

    using RawConfig = Config;
    using ProcessConfig = Config;
    using PostConfig = Config;
};
