#pragma once
#include "imx335_reg.hpp"
#include "sccb.hpp"

class Imx335 {
  public:
    Imx335(ISccb &sccb) : sccb(sccb) {}
    bool Init();
    uint32_t ReadId();
    bool SetStream(bool on);
    bool SetMode(uint8_t mode, uint8_t bits = 10); // mode: 0=2592x1944, 1=1312x972 bin; bits: 10/12
    bool SetExposure(uint32_t us);
    bool SetGain(uint32_t mDb);
    bool SetExposureGain(uint32_t us, uint32_t mDb); // одним HOLD-окном
    bool EnableTestPattern(uint8_t mode);

    uint32_t GainMdb() const { return lastGainMdb; }

  private:
    bool WriteTable(const imx335::Reg *regs, uint16_t n);

    static constexpr uint16_t Addr = 0x34;
    static constexpr uint16_t RegId = 0x3912;
    static constexpr uint16_t RegMode = 0x3000;
    static constexpr uint16_t RegHold = 0x3001;
    static constexpr uint16_t RegVmax = 0x3030;
    static constexpr uint16_t RegShr = 0x3058;
    static constexpr uint16_t RegGain = 0x30E8;

    uint32_t linesPerMs = 135;      // строк на 1 мс (полный режим)
    uint32_t lastExposureUs = 30000;
    uint32_t lastGainMdb = 0;
    uint8_t currentMode = 0;
    uint8_t bitDepth = 10;

    ISccb &sccb;
};