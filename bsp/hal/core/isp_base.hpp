#pragma once
#include "cstdint"

struct IspTypes
{
    enum class Inp : uint8_t { Rggb, Grbg, Gbrg, Bggr };
    enum class Out : uint8_t { Rgb565, Rgb888, Yuv422, Yuv420 };

    struct Config
    {
        uint16_t width = 0;
        uint16_t height = 0;
        uint8_t bits = 10;
        Inp inp = Inp::Rggb;
        Out out = Out::Yuv420;
    };
};

template <class Derived>
class IspBase : public IspTypes {
  public:
    bool configExposure(Config *config) { return self().configExposureImpl(config); };
    bool enableExposure() { return self().enableExposureImpl(); }
    bool disableExposure() { return self().disableExposureImpl(); }

    bool configDemosaicing(Config *config) { return self().configDemosaicingImpl(config); }
    bool enableDemosaicing() { return self().enableDemosaicingImpl(); }
    bool disableDemosaicing() { return self().disableDemosaicingImpl(); }

    bool configRgb2Yuv() { return self().configRgb2YuvImpl(); }
    bool enableRgb2Yuv() { return self().enableRgb2YuvImpl(); }
    bool disableRgb2Yuv() { return self().disableRgb2YuvImpl(); }

  protected:
    IspBase() = default;
    ~IspBase() = default;

  private:
    Derived &self() { return static_cast<Derived &>(*this); }
    Config config = {};
};
