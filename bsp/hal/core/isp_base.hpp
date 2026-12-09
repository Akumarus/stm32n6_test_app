#pragma once
#include "cstdint"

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
        uint32_t red;
        uint32_t green;
        uint32_t blue;
    };

    struct Config
    {
        uint16_t width = 0;
        uint16_t height = 0;
        uint8_t bits = 10;
        Inp inp = Inp::Rggb;
        Out out = Out::Yuv420;
        WBGain wb;
    };
};

template <class Derived>
class IspBase : public IspTypes {
  public:
    bool configWhiteBalance(Config *config) { return self().configWhiteBalanceImpl(config); };
    bool enableWhiteBalance() { return self().enableWhiteBalanceImpl(); }
    bool disableWhiteBalance() { return self().disableWhiteBalanceImpl(); }

    bool configDemosaicing(Config *config) { return self().configDemosaicingImpl(config); }
    bool enableDemosaicing() { return self().enableDemosaicingImpl(); }
    bool disableDemosaicing() { return self().disableDemosaicingImpl(); }

    bool configRgb2Yuv() { return self().configRgb2YuvImpl(); }
    bool enableRgb2Yuv() { return self().enableRgb2YuvImpl(); }
    bool disableRgb2Yuv() { return self().disableRgb2YuvImpl(); }

    IspBase() = default;
    ~IspBase() = default;

  private:
    Derived &self() { return static_cast<Derived &>(*this); }
    Config config = {};
};
