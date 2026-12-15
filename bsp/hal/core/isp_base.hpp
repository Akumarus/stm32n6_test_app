#pragma once
#include <cstdint>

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
    };

    struct BlackLevel
    {
        uint8_t red = 0;
        uint8_t green = 0;
        uint8_t blue = 0;
    };

    struct Contrast
    {
        uint8_t lum[9] = {16, 16, 16, 16, 16, 16, 16, 16, 16};
    };

    struct CropSize
    {
        uint32_t hStart;
        uint32_t vStart;
        uint32_t hSize;
        uint32_t vSize;
    };

    struct DownSize
    {
        uint32_t hInp;
        uint32_t vInp;
        uint32_t hOut;
        uint32_t vOut;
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
        /* Цифровая экспозиционная компенсация x1000 (1000 = 1x).
           Умножает все три канала вместе с балансом белого. */
        uint32_t exposure = 1000;
        BlackLevel blackLevel;
        Contrast contrast;
        CropSize cs;
        DownSize ds;
    };
};

template <class Derived>
class IspBase : public IspTypes {
  public:
    /* Processing */
    bool configBadPixelRemoval(uint32_t strength)
    {
        return self().configBadPixelRemovalImpl(strength);
    }
    bool enableBadPixelRemoval() { return self().enableBadPixelRemovalImpl(); }
    bool disableBadPixelRemoval() { return self().disableBadPixelRemovalImpl(); }
    bool readBadPixelCount(uint32_t *count) { return self().readBadPixelCountImpl(count); }
    bool setBadPixelAuto(bool on) { return self().setBadPixelAutoImpl(on); }
    bool badPixelAutoStep(uint32_t gainMdb) { return self().badPixelAutoStepImpl(gainMdb); }
    uint32_t badPixelStrength() { return self().badPixelStrengthImpl(); }
    bool badPixelAuto() { return self().badPixelAutoImpl(); }
    bool badPixelEnabled() { return self().badPixelEnabledImpl(); }

    bool configBlackLevel(Config *config) { return self().configBlackLevelImpl(config); }
    bool enableBlackLevel() { return self().enableBlackLevelImpl(); }
    bool disableBlackLevel() { return self().disableBlackLevelImpl(); }

    bool configContrast(Config *config) { return self().configContrastImpl(config); }
    bool enableContrast() { return self().enableContrastImpl(); }
    bool disableContrast() { return self().disableContrastImpl(); }

    bool configWhiteBalance(Config *config) { return self().configWhiteBalanceImpl(config); };
    bool enableWhiteBalance() { return self().enableWhiteBalanceImpl(); }
    bool disableWhiteBalance() { return self().disableWhiteBalanceImpl(); }

    bool configDemosaicing(Config *config) { return self().configDemosaicingImpl(config); }
    bool enableDemosaicing() { return self().enableDemosaicingImpl(); }
    bool disableDemosaicing() { return self().disableDemosaicingImpl(); }

    /* Post-processing */
    bool configFormat(Config *config) { return self().configFormatImpl(config); }
    bool configCrop(Config *config) { return self().configCropImpl(config); }
    bool enableCrop() { return self().enableCropImpl(); }
    bool disableCrop() { return self().disableCropImpl(); }

    bool configDownsize(Config *config) { return self().configDownsizeImpl(config); }
    bool enableDownsize() { return self().enableDownsizeImpl(); }
    bool disableDownsize() { return self().disableDownsizeImpl(); }

    bool configRgb2Yuv() { return self().configRgb2YuvImpl(); }
    bool enableRgb2Yuv() { return self().enableRgb2YuvImpl(); }
    bool disableRgb2Yuv() { return self().disableRgb2YuvImpl(); }

    bool enableGamma() { return self().enableGammaImpl(); }
    bool disableGamma() { return self().disableGammaImpl(); }

    IspBase() = default;
    ~IspBase() = default;

  private:
    Derived &self() { return static_cast<Derived &>(*this); }
    Config config = {};
};
