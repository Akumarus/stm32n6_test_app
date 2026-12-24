#pragma once
#include "../macro.hpp"
#include "../video/sensor.hpp"
#include "imx662_reg.hpp"
#include "sccb.hpp"

class Imx662 : public Sensor {
  public:
    explicit Imx662(ISccb &sccb) : sccb(sccb) {}

    static bool Probe(ISccb &sccb, uint16_t &addr);
    void SetAddress(uint16_t addr) { addr_ = addr; }

    bool Init() override;
    uint32_t ReadId();
    bool SetStream(bool on) override;
    bool SetMode(uint8_t mode, uint8_t bits = 10) override;
    bool SetExposure(uint32_t us) override;
    bool SetGain(uint32_t mDb) override;
    bool SetExposureGain(uint32_t us, uint32_t mDb) override;
    bool SetHdr(bool on) override;
    bool SetHdrExposure(uint32_t longUs, uint32_t shortUs) override;
    bool HdrSupported() const override { return true; }

    uint32_t GainMdb() const override { return lastGainMdb; }
    const char *Name() const override { return "IMX662"; }
    IspTypes::Inp BayerPattern() const override { return IspTypes::Inp::Rggb; }
    uint32_t LinkBitrateMbps() const override;
    SensorModeGeometry ModeGeometry(uint8_t sensorMode) const override;

  private:
    bool WriteTable(const imx662::Reg *regs, uint16_t n);
    bool ReadVmax(uint32_t &vmax);

    static constexpr uint16_t DefaultAddr = 0x34;
    static constexpr uint16_t RegBlkLevel = 0x30DC;
    static constexpr uint16_t RegBlkLevelMsb = 0x30DD;
    static constexpr uint16_t RegMode = 0x3000;
    static constexpr uint16_t RegHold = 0x3001;
    static constexpr uint16_t RegXmsta = 0x3002;
    static constexpr uint16_t RegVmax = 0x3028;
    static constexpr uint16_t RegShr = 0x3050;
    static constexpr uint16_t RegShr1 = 0x3054;
    static constexpr uint16_t RegRhs1 = 0x3060;
    static constexpr uint16_t RegGain = 0x3070;
    static constexpr uint16_t RegMDBIT = 0x3023;
    static constexpr uint16_t RegAdbit = 0x3022;

    static constexpr uint32_t LinesPerMsNum = 3;
    static constexpr uint32_t LinesPerMsDen = 80; // 3/80 строки на мкс
    static constexpr uint32_t ShrMin = 4;      // SHR0 >= 4 (RM)
    static constexpr uint32_t DolShrMin = 5;   // Минимум SHR1 в DOL (Clear HDR AppNote)
    static constexpr uint32_t DolRhs1 = 81;    // RHS1 для DOL 2 frame VC (2 lane)
    static constexpr uint32_t GainMaxMdb = 72000; // 0..72 дБ, шаг 0.3 дБ
    static constexpr uint16_t GainMaxCode = 240;  // код усиления 0..240

    static constexpr uint32_t FullBitrateMbps = 720;
    static constexpr uint32_t BinnBitrateMbps = 594;

    static constexpr uint32_t FullW = 1936;
    static constexpr uint32_t FullH = 1100;
    static constexpr uint32_t BinnW = 968;
    static constexpr uint32_t BinnH = 550;

    static constexpr SensorModeGeometry FullGeometry{FullW, FullH};
    static constexpr SensorModeGeometry BinnGeometry{BinnW, BinnH};

    uint32_t lastExposureUs = 30000;
    uint32_t lastGainMdb = 0;
    uint8_t currentMode = 0;
    uint8_t bitDepth = 10;
    bool hdr_ = false;
    uint32_t hdrLongUs_ = 20000;
    uint32_t hdrShortUs_ = 2000;
    uint16_t addr_ = DefaultAddr;

    ISccb &sccb;
};
