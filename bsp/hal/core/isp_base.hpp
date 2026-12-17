#pragma once
#include <cstdint>

/* Формат, в котором DCMIPP pipe1 отдаёт кадр в VENC. */
enum class VideoFormat : uint8_t {
    Rgb565 = 0, /* DCMIPP отдаёт RGB565, RGB→YUV делает VENC */
    Yuv420 = 1, /* DCMIPP отдаёт YUV420_3 (YV12), VENC кодирует как есть */
};

/* Размеры сенсора и выходного кадра плюс параметры вертикального кропа
   для выбранного режима сенсора/выхода. */
struct OutputResolution
{
    uint32_t sensorWidth;
    uint32_t sensorHeight;
    uint32_t width;
    uint32_t height;
    uint32_t cropHeight;
    uint32_t cropStart;
};

struct IspTypes
{
    enum class Inp : uint8_t { Rggb, Grbg, Gbrg, Bggr };
    enum class Out : uint8_t { Rgb565, Rgb888, Yuv422, Yuv420 };

    struct ShiftMult
    {
        uint8_t mult;
        uint8_t shift;
    };

    struct WBGain
    {
        uint32_t red = 1000;
        uint32_t green = 1000;
        uint32_t blue = 1000;

        static constexpr WBGain make(uint32_t red = 1000, uint32_t green = 1000,
                                     uint32_t blue = 1000)
        {
            return {red, green, blue};
        }
    };

    struct BlackLevel
    {
        uint8_t red = 0;
        uint8_t green = 0;
        uint8_t blue = 0;

        static constexpr BlackLevel make(uint8_t red = 0, uint8_t green = 0, uint8_t blue = 0)
        {
            return {red, green, blue};
        }
    };

    struct Contrast
    {
        uint8_t lum[9] = {16, 16, 16, 16, 16, 16, 16, 16, 16};

        static constexpr Contrast make() { return {}; }

        static constexpr Contrast make(const uint8_t (&values)[9])
        {
            Contrast result{};
            for (uint8_t i = 0; i < 9; ++i)
                result.lum[i] = values[i];
            return result;
        }
    };

    struct CropSize
    {
        uint32_t hStart = 0;
        uint32_t vStart = 0;
        uint32_t hSize = 0;
        uint32_t vSize = 0;

        static constexpr CropSize make(uint32_t hStart = 0, uint32_t vStart = 0, uint32_t hSize = 0,
                                       uint32_t vSize = 0)
        {
            return {hStart, vStart, hSize, vSize};
        }
    };

    struct DownSize
    {
        uint32_t hInp = 0;
        uint32_t vInp = 0;
        uint32_t hOut = 0;
        uint32_t vOut = 0;

        static constexpr DownSize make(uint32_t hInp = 0, uint32_t vInp = 0, uint32_t hOut = 0,
                                       uint32_t vOut = 0)
        {
            return {hInp, vInp, hOut, vOut};
        }
    };

    struct BadPixel
    {
        uint8_t strength = 0;
        bool enabled = true;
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
    };

    struct RawFrame
    {
        const uint8_t *data = nullptr;
        uint32_t size = 0;
    };

    struct ProcessedFrame
    {
        const uint8_t *data = nullptr;
        uint32_t size = 0;
    };

    using RawConfig = Config;
    using ProcessConfig = Config;
    using PostConfig = Config;
};

template <class Derived>
class IspBase : public IspTypes {
  public:
    IspBase() = default;
    ~IspBase() = default;

    bool config(const Config &config) { return self().configImpl(config); }
    bool enable() { return self().enableImpl(); }
    bool disable() { return self().disableImpl(); }

  private:
    Derived &self() { return static_cast<Derived &>(*this); }
    const Derived &self() const { return static_cast<const Derived &>(*this); }
};
