#pragma once
#include "../macro.hpp"
#include "../video/sensor.hpp"
#include "imx335_reg.hpp"
#include "sccb.hpp"

class Imx335 : public Sensor {
  public:
    explicit Imx335(ISccb &sccb) : sccb(sccb) {}

    static bool Probe(ISccb &sccb, uint16_t &addr);

    bool Init() override;
    uint32_t ReadId();
    bool SetStream(bool on) override;
    bool SetMode(uint8_t mode,
                 uint8_t bits = 10) override; // mode: 0=2592x1944, 1=1312x972 bin; bits: 10/12
    bool SetExposure(uint32_t us) override;
    bool SetGain(uint32_t mDb) override;
    bool SetExposureGain(uint32_t us, uint32_t mDb) override; // одним HOLD-окном
    bool SetHdr(bool on) override;
    bool SetHdrExposure(uint32_t longUs, uint32_t shortUs) override;
    bool HdrSupported() const override { return false; }
    bool EnableTestPattern(uint8_t mode);

    uint32_t GainMdb() const override { return lastGainMdb; }
    const char *Name() const override { return "IMX335"; }
    IspTypes::Inp BayerPattern() const override { return IspTypes::Inp::Rggb; }
    uint32_t LinkBitrateMbps() const override;
    SensorModeGeometry ModeGeometry(uint8_t sensorMode) const override;

  private:
    bool WriteTable(const imx335::Reg *regs, uint16_t n);
    bool ReadVmax(uint32_t &vmax);

    static constexpr uint16_t Addr = 0x34;
    static constexpr uint16_t RegId = 0x3912;
    static constexpr uint8_t ChipId = 0x00;

    static constexpr uint32_t FullW = 2592;
    static constexpr uint32_t FullH = 1944;
    static constexpr uint32_t BinnW = 1312;
    static constexpr uint32_t BinnH = 972;

    static constexpr SensorModeGeometry FullGeometry{FullW, FullH};
    static constexpr SensorModeGeometry BinnGeometry{BinnW, BinnH};
    static constexpr uint16_t RegMode = 0x3000;
    static constexpr uint16_t RegHold = 0x3001;
    static constexpr uint16_t RegVmax = 0x3030;
    static constexpr uint16_t RegShr = 0x3058;
    static constexpr uint16_t RegGain = 0x30E8;
    static constexpr uint32_t ShrMin = 9;
    static constexpr uint32_t GainMaxMdb = 30000;
    static constexpr uint8_t GainMaxCode = 100;

    uint32_t linesPerMs = 135; // строк на 1 мс (полный режим)
    uint32_t lastExposureUs = 30000;
    uint32_t lastGainMdb = 0;
    uint8_t currentMode = 0;
    uint8_t bitDepth = 10;

    ISccb &sccb;
};