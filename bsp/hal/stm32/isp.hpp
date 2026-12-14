#pragma once
#include "dcmipp.h"
#include "isp_base.hpp"

class Isp final : public IspBase<Isp> {
    friend class IspBase<Isp>;

  public:
    constexpr Isp(DCMIPP_TypeDef *dcmipp, uint32_t pipe) : dcmipp(dcmipp), pipe(pipe) {}
    bool calibrateBlackLevel(uint32_t width, uint32_t height, uint8_t bits, uint8_t *red,
                             uint8_t *green, uint8_t *blue);

    /* Живое превью через pipe2: share + запуск/остановка.
       Сама конфигурация — через configFormat/configCrop/configDownsize. */
    bool enableShare();
    bool enablePipe2(uint32_t addr);
    bool disablePipe2();

  private:
    /* Processing */
    bool configBadPixelRemovalImpl(uint32_t strength);
    bool enableBadPixelRemovalImpl();
    bool disableBadPixelRemovalImpl();
    bool readBadPixelCountImpl(uint32_t *count);
    bool setBadPixelAutoImpl(bool on);
    bool badPixelAutoStepImpl(uint32_t gainMdb);
    uint32_t badPixelStrengthImpl() { return badPixelStrength_; }
    bool badPixelAutoImpl() { return badPixelAuto_; }
    bool badPixelEnabledImpl() { return badPixelEnabled_; }

    bool configBlackLevelImpl(Config *config);
    bool enableBlackLevelImpl();
    bool disableBlackLevelImpl();

    bool configContrastImpl(Config *config);
    bool enableContrastImpl();
    bool disableContrastImpl();

    bool configWhiteBalanceImpl(Config *config);
    bool enableWhiteBalanceImpl();
    bool disableWhiteBalanceImpl();

    bool configDemosaicingImpl(Config *config);
    bool enableDemosaicingImpl();
    bool disableDemosaicingImpl();

    /* Post-processing */
    bool configFormatImpl(Config *config);

    bool configCropImpl(Config *config);
    bool enableCropImpl();
    bool disableCropImpl();

    bool configDownsizeImpl(Config *config);
    bool enableDownsizeImpl();
    bool disableDownsizeImpl();

    bool configRgb2YuvImpl();
    bool enableRgb2YuvImpl();
    bool disableRgb2YuvImpl();

    bool enableGammaImpl();
    bool disableGammaImpl();
    bool setCcmImpl();

    static ShiftMult gain2ShiftMult(uint32_t milli);
    static uint32_t toHalRgb(Inp inp);
    static uint32_t toHalFmt(Out out);

    DCMIPP_TypeDef *dcmipp;
    uint32_t pipe;

    uint32_t badPixelStrength_ = 0;
    uint32_t badPixelLpf_ = 0;
    bool badPixelAuto_ = false;
    bool badPixelEnabled_ = false;
};
