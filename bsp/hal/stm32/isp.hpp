#pragma once
#include "dcmipp.h"
#include "isp_base.hpp"

class Isp final : public IspBase<Isp> {
    friend class IspBase<Isp>;

  public:
    constexpr Isp(DCMIPP_TypeDef *dcmipp, uint32_t pipe) : dcmipp(dcmipp), pipe(pipe) {}
    bool calibrateBlackLevel(uint32_t width, uint32_t height, uint8_t bits, uint8_t *red,
                             uint8_t *green, uint8_t *blue);

  private:
    bool configWhiteBalanceImpl(Config *config);
    bool enableWhiteBalanceImpl();
    bool disableWhiteBalanceImpl();

    bool configBlackLevelImpl(Config *config);
    bool enableBlackLevelImpl();
    bool disableBlackLevelImpl();

    bool configDemosaicingImpl(Config *config);
    bool enableDemosaicingImpl();
    bool disableDemosaicingImpl();

    bool configRgb2YuvImpl();
    bool enableRgb2YuvImpl();
    bool disableRgb2YuvImpl();

    bool setGammaImpl(bool on);
    bool setCcmImpl();

    static ShiftMult gain2ShiftMult(uint32_t milli);
    static uint32_t toHalRgb(Inp inp);

    DCMIPP_TypeDef *dcmipp;
    uint32_t pipe;
};