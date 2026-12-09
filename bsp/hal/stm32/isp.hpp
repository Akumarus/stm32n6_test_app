#pragma once
#include "dcmipp.h"
#include "isp_base.hpp"

class Isp final : public IspBase<Isp> {
    friend class IspBase<Isp>;

  public:
    constexpr Isp(DCMIPP_TypeDef *dcmipp, uint32_t pipe) : dcmipp(dcmipp), pipe(pipe) {}

  private:
    bool configWhiteBalanceImpl(Config *config);
    bool enableWhiteBalanceImpl();
    bool disableWhiteBalanceImpl();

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