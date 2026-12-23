#pragma once
#include "imx662_reg.hpp"
#include "sccb.hpp"

class Imx662 {
  public:
    explicit Imx662(ISccb &sccb) : sccb(sccb) {}

    /* Проверяет наличие IMX662 по регистру BLKLEVEL (у сенсора нет chip ID).
       Перебирает все 4 возможных адреса SLAMODE1/0; найденный адрес
       возвращает в addr (в формате HAL: 7-битный адрес << 1). */
    static bool Probe(ISccb &sccb, uint16_t &addr);

    /* Ищет любой отвечающий IMX662 адрес (для принудительного режима). */
    static bool FindAddress(ISccb &sccb, uint16_t &addr);

    void SetAddress(uint16_t addr) { addr_ = addr; }

    bool Init();
    uint32_t ReadId();
    bool SetStream(bool on);
    bool SetMode(uint8_t mode, uint8_t bits = 10); // mode: 0=1920x1080, 1=960x540 binning; bits: 10/12
    bool SetExposure(uint32_t us);
    bool SetGain(uint32_t mDb);
    bool SetExposureGain(uint32_t us, uint32_t mDb); // одним HOLD-окном

    uint32_t GainMdb() const { return lastGainMdb; }

  private:
    bool WriteTable(const imx662::Reg *regs, uint16_t n);
    bool WriteReg(uint16_t reg, uint8_t val);
    bool ReadVmax(uint32_t &vmax);

    static constexpr uint16_t DefaultAddr = 0x34;
    static constexpr uint16_t RegBlkLevel = 0x30DC;
    static constexpr uint16_t RegBlkLevelMsb = 0x30DD;
    static constexpr uint16_t RegMode = 0x3000;
    static constexpr uint16_t RegHold = 0x3001;
    static constexpr uint16_t RegXmsta = 0x3002;
    static constexpr uint16_t RegVmax = 0x3028;
    static constexpr uint16_t RegShr = 0x3050;
    static constexpr uint16_t RegGain = 0x3070;
    static constexpr uint16_t RegMDBIT = 0x3023;
    static constexpr uint16_t RegAdbit = 0x3022;

    /* HMAX = 1980, внутренний пиксельный клок 74.25 МГц:
       1H = 1980 / 74.25e6 = 26.6667 мкс, 37.5 строк на 1 мс. */
    static constexpr uint32_t LinesPerMsNum = 3;
    static constexpr uint32_t LinesPerMsDen = 80; // 3/80 строки на мкс
    static constexpr uint32_t ShrMin = 4;         // SHR0 >= 4 (RM)
    static constexpr uint32_t GainMaxMdb = 72000; // 0..72 дБ, код 0..240, шаг 0.3 дБ

    uint32_t lastExposureUs = 30000;
    uint32_t lastGainMdb = 0;
    uint8_t currentMode = 0;
    uint8_t bitDepth = 10;
    uint16_t addr_ = DefaultAddr;

    ISccb &sccb;
};
