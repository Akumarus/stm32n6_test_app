#include "imx662.hpp"

namespace {

/* 8-битные адреса записи для всех вариантов SLAMODE1/0 (7-битные 0x1A,
   0x10, 0x36, 0x37). */
constexpr uint16_t SlaveAddresses[] = {0x34, 0x20, 0x6C, 0x6E};

bool ReadBlkLevel(ISccb &sccb, uint16_t addr, uint8_t &blk, uint8_t &blkMsb)
{
    if (!sccb.Read(addr, 0x30DC, &blk))
        return false;
    if (!sccb.Read(addr, 0x30DD, &blkMsb))
        return false;

    /* У IMX662 BLKLEVEL[11:0] после сброса = 0x032 (младший байт 0x32).
       Старший байт содержит фиксированный бит 6 (0x40), хотя некоторые
       драйверы его обнуляют — допускаем оба варианта. */
    return blk == 0x32 && (blkMsb == 0x40 || blkMsb == 0x00);
}

} // namespace

bool Imx662::FindAddress(ISccb &sccb, uint16_t &addr)
{
    for (uint16_t a : SlaveAddresses) {
        uint8_t blk = 0;
        if (sccb.Read(a, RegBlkLevel, &blk)) {
            addr = a;
            return true;
        }
    }
    return false;
}

bool Imx662::Probe(ISccb &sccb, uint16_t &addr)
{
    for (uint16_t a : SlaveAddresses) {
        uint8_t blk = 0;
        uint8_t blkMsb = 0;
        if (ReadBlkLevel(sccb, a, blk, blkMsb)) {
            addr = a;
            return true;
        }
    }
    return false;
}

bool Imx662::Init()
{
    return SetMode(0, 10);
}

bool Imx662::WriteReg(uint16_t reg, uint8_t val)
{
    return sccb.Write(addr_, reg, &val, 1);
}

bool Imx662::ReadVmax(uint32_t &vmax)
{
    uint8_t vb[3];
    if (!sccb.Read(addr_, RegVmax + 0, &vb[0], 1))
        return false;
    if (!sccb.Read(addr_, RegVmax + 1, &vb[1], 1))
        return false;
    if (!sccb.Read(addr_, RegVmax + 2, &vb[2], 1))
        return false;
    vmax = (uint32_t)vb[0] | ((uint32_t)vb[1] << 8) | ((uint32_t)vb[2] << 16);
    return true;
}

bool Imx662::SetMode(uint8_t mode, uint8_t bits)
{
    /* Переводим сенсор в standby и останавливаем master mode перед сменой
       S-регистров (INCK_SEL, LANEMODE, ADDMODE и т.п.). */
    bool res = WriteReg(RegMode, 0x01);
    HAL_Delay(30);
    res = WriteReg(RegXmsta, 0x01) && res;

    res = WriteTable(imx662::Common, sizeof(imx662::Common) / sizeof(imx662::Common[0])) && res;

    if (mode != 0) {
        res = WriteTable(imx662::Binning, sizeof(imx662::Binning) / sizeof(imx662::Binning[0])) && res;
        /* Официальная таблица binning — AD10/Output12; для 10-битного
           DCMIPP-тракта переключаем MDBIT на RAW10. */
        res = WriteReg(RegMDBIT, bits == 12 ? 0x01 : 0x00) && res;
        currentMode = 1;
    } else {
        if (bits == 12) {
            res = WriteTable(imx662::AllPixel12,
                             sizeof(imx662::AllPixel12) / sizeof(imx662::AllPixel12[0])) &&
                  res;
        }
        currentMode = 0;
    }

    bitDepth = bits;
    HAL_Delay(10);

    /* После смены режима восстанавливаем последние экспозицию и усиление. */
    SetExposure(lastExposureUs);
    SetGain(lastGainMdb);
    return res;
}

uint32_t Imx662::ReadId()
{
    uint8_t data = 0xFF;
    sccb.Read(addr_, RegBlkLevel, &data);
    return data;
}

bool Imx662::SetStream(bool on)
{
    if (on) {
        /* Сначала снимаем standby, ждём стабилизацию, затем запускаем master mode. */
        if (!WriteReg(RegMode, 0x00))
            return false;
        HAL_Delay(30);
        return WriteReg(RegXmsta, 0x00);
    }

    if (!WriteReg(RegMode, 0x01))
        return false;
    HAL_Delay(30);
    return WriteReg(RegXmsta, 0x01);
}

bool Imx662::SetExposure(uint32_t us)
{
    uint32_t lines =
        (uint32_t)(((uint64_t)us * LinesPerMsNum + LinesPerMsDen / 2u) / LinesPerMsDen);
    if (lines < 1)
        lines = 1;

    uint32_t vmax = 0;
    if (!ReadVmax(vmax))
        return false;
    if (lines >= vmax)
        return false; // защита от underflow

    uint32_t shr = (vmax - lines) & ~1u; // SHR0 должен быть кратен 2
    if (shr < ShrMin)
        return false;

    if (!WriteReg(RegHold, 1))
        return false;
    uint8_t sb[3] = {uint8_t(shr), uint8_t(shr >> 8), uint8_t(shr >> 16)};
    bool ok = sccb.Write(addr_, RegShr + 0, &sb[0], 1) &&
              sccb.Write(addr_, RegShr + 1, &sb[1], 1) &&
              sccb.Write(addr_, RegShr + 2, &sb[2], 1);
    if (!WriteReg(RegHold, 0))
        ok = false;

    if (ok)
        lastExposureUs = us;
    return ok;
}

bool Imx662::SetGain(uint32_t mDb)
{
    if (mDb > GainMaxMdb)
        mDb = GainMaxMdb;
    uint16_t code = uint16_t(mDb / 300u);
    if (code > 240u)
        code = 240u;

    if (!WriteReg(RegHold, 1))
        return false;
    uint8_t gb[2] = {uint8_t(code), uint8_t((code >> 8) & 0x07u)};
    bool ok = sccb.Write(addr_, RegGain + 0, &gb[0], 1) &&
              sccb.Write(addr_, RegGain + 1, &gb[1], 1);
    if (!WriteReg(RegHold, 0))
        ok = false;

    if (ok)
        lastGainMdb = mDb;
    return ok;
}

bool Imx662::SetExposureGain(uint32_t us, uint32_t mDb)
{
    /* Экспозиция и усиление в одном HOLD-окне, чтобы не было промежуточного
       кадра с несогласованными настройками (важно для авто-экспозиции). */
    uint32_t lines =
        (uint32_t)(((uint64_t)us * LinesPerMsNum + LinesPerMsDen / 2u) / LinesPerMsDen);
    if (lines < 1)
        lines = 1;

    uint32_t vmax = 0;
    if (!ReadVmax(vmax))
        return false;
    if (lines >= vmax)
        return false;

    uint32_t shr = (vmax - lines) & ~1u;
    if (shr < ShrMin)
        return false;

    if (mDb > GainMaxMdb)
        mDb = GainMaxMdb;
    uint16_t code = uint16_t(mDb / 300u);
    if (code > 240u)
        code = 240u;

    if (!WriteReg(RegHold, 1))
        return false;

    uint8_t sb[3] = {uint8_t(shr), uint8_t(shr >> 8), uint8_t(shr >> 16)};
    uint8_t gb[2] = {uint8_t(code), uint8_t((code >> 8) & 0x07u)};
    bool ok = sccb.Write(addr_, RegShr + 0, &sb[0], 1) &&
              sccb.Write(addr_, RegShr + 1, &sb[1], 1) &&
              sccb.Write(addr_, RegShr + 2, &sb[2], 1) &&
              sccb.Write(addr_, RegGain + 0, &gb[0], 1) &&
              sccb.Write(addr_, RegGain + 1, &gb[1], 1);
    if (!WriteReg(RegHold, 0))
        ok = false;

    if (ok) {
        lastExposureUs = us;
        lastGainMdb = mDb;
    }
    return ok;
}

bool Imx662::WriteTable(const imx662::Reg *regs, uint16_t n)
{
    for (uint16_t i = 0; i < n; i++) {
        if (!WriteReg(regs[i].addr, regs[i].val))
            return false;
    }
    return true;
}
