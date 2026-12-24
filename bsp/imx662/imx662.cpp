#include "imx662.hpp"

uint32_t Imx662::LinkBitrateMbps() const
{
    return currentMode ? BinnBitrateMbps : FullBitrateMbps;
}

SensorModeGeometry Imx662::ModeGeometry(uint8_t sensorMode) const
{
    return sensorMode ? BinnGeometry : FullGeometry;
}

constexpr uint16_t SlaveAddresses[] = {0x34, 0x20, 0x6C, 0x6E};

bool ReadBlkLevel(ISccb &sccb, uint16_t addr, uint8_t &blk, uint8_t &blkMsb)
{
    RETURN_IF_FALSE(sccb.Read(addr, 0x30DC, &blk));
    RETURN_IF_FALSE(sccb.Read(addr, 0x30DD, &blkMsb));
    return blk == 0x32 && (blkMsb == 0x40 || blkMsb == 0x00);
}

bool Imx662::Probe(ISccb &sccb, uint16_t &addr)
{
    for (uint16_t a : SlaveAddresses) {
        uint8_t blk = 0, blkMsb = 0;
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

bool Imx662::ReadVmax(uint32_t &vmax)
{
    uint8_t vb[3];
    RETURN_IF_FALSE(sccb.Read(addr_, RegVmax + 0, &vb[0], 1));
    RETURN_IF_FALSE(sccb.Read(addr_, RegVmax + 1, &vb[1], 1));
    RETURN_IF_FALSE(sccb.Read(addr_, RegVmax + 2, &vb[2], 1));
    vmax = (uint32_t)vb[0] | ((uint32_t)vb[1] << 8) | ((uint32_t)vb[2] << 16);
    return true;
}

bool Imx662::SetMode(uint8_t mode, uint8_t bits)
{
    RETURN_IF_TRUE(mode > 1);
    RETURN_IF_TRUE(bits != 10 && bits != 12);

    RETURN_IF_FALSE(sccb.WriteReg(addr_, RegMode, 0x01));
    HAL_Delay(30);
    RETURN_IF_FALSE(sccb.WriteReg(addr_, RegXmsta, 0x01));

    RETURN_IF_FALSE(WriteTable(imx662::Common, sizeof(imx662::Common) / sizeof(imx662::Common[0])));

    if (mode != 0) {
        RETURN_IF_FALSE(
            WriteTable(imx662::Binning, sizeof(imx662::Binning) / sizeof(imx662::Binning[0])));
        if (!hdr_)
            RETURN_IF_FALSE(sccb.WriteReg(addr_, RegMDBIT, bits == 12 ? 0x01 : 0x00));
        currentMode = 1;
    } else {
        if (!hdr_ && bits == 12) {
            RETURN_IF_FALSE(WriteTable(imx662::AllPixel12,
                                       sizeof(imx662::AllPixel12) / sizeof(imx662::AllPixel12[0])));
        }
        currentMode = 0;
    }

    if (hdr_) {
        RETURN_IF_FALSE(WriteTable(imx662::Dol2Frame,
                                   sizeof(imx662::Dol2Frame) / sizeof(imx662::Dol2Frame[0])));
        if (bits == 12) {
            RETURN_IF_FALSE(WriteTable(imx662::AllPixel12,
                                       sizeof(imx662::AllPixel12) / sizeof(imx662::AllPixel12[0])));
        } else if (mode != 0) {
            RETURN_IF_FALSE(sccb.WriteReg(addr_, RegMDBIT, 0x00));
        }
    }

    bitDepth = bits;
    HAL_Delay(10);

    if (hdr_) {
        RETURN_IF_FALSE(SetHdrExposure(hdrLongUs_, hdrShortUs_));
    } else {
        RETURN_IF_FALSE(SetExposure(lastExposureUs));
    }
    RETURN_IF_FALSE(SetGain(lastGainMdb));
    return true;
}

uint32_t Imx662::ReadId()
{
    uint8_t data = 0xFF;
    sccb.Read(addr_, RegBlkLevel, &data);
    return data;
}

bool Imx662::SetHdr(bool on)
{
    hdr_ = on;
    return true;
}

bool Imx662::SetHdrExposure(uint32_t longUs, uint32_t shortUs)
{
    RETURN_IF_ZERO(longUs);
    RETURN_IF_ZERO(shortUs);

    uint32_t vmax = 0;
    RETURN_IF_FALSE(ReadVmax(vmax));

    const uint32_t periodLines = vmax * 2u;
    uint32_t longLines =
        (uint32_t)(((uint64_t)longUs * LinesPerMsNum + LinesPerMsDen / 2u) / LinesPerMsDen);
    if (longLines < 1)
        longLines = 1;
    const uint32_t maxLongLines =
        periodLines > DolShrMin ? periodLines - DolShrMin : 1u;
    if (longLines > maxLongLines)
        longLines = maxLongLines;
    uint32_t shr0 = (periodLines - longLines) & ~1u;
    if (shr0 < DolShrMin)
        shr0 = DolShrMin;

    uint32_t shortLines =
        (uint32_t)(((uint64_t)shortUs * LinesPerMsNum + LinesPerMsDen / 2u) / LinesPerMsDen);
    if (shortLines < 1)
        shortLines = 1;
    const uint32_t maxShortLines = DolRhs1 > DolShrMin ? DolRhs1 - DolShrMin : 1u;
    if (shortLines > maxShortLines)
        shortLines = maxShortLines;
    const uint32_t shr1 = DolRhs1 - shortLines;

    const uint8_t sb0[3] = {uint8_t(shr0), uint8_t(shr0 >> 8), uint8_t(shr0 >> 16)};
    const uint8_t sb1[3] = {uint8_t(shr1), uint8_t(shr1 >> 8), uint8_t(shr1 >> 16)};
    const uint8_t rb1[3] = {uint8_t(DolRhs1), uint8_t(DolRhs1 >> 8), uint8_t(DolRhs1 >> 16)};

    RETURN_IF_FALSE(sccb.WriteReg(addr_, RegHold, 1));
    bool ok = sccb.WriteReg(addr_, RegShr + 0, sb0[0]) &&
              sccb.WriteReg(addr_, RegShr + 1, sb0[1]) &&
              sccb.WriteReg(addr_, RegShr + 2, sb0[2]) &&
              sccb.WriteReg(addr_, RegShr1 + 0, sb1[0]) &&
              sccb.WriteReg(addr_, RegShr1 + 1, sb1[1]) &&
              sccb.WriteReg(addr_, RegShr1 + 2, sb1[2]) &&
              sccb.WriteReg(addr_, RegRhs1 + 0, rb1[0]) &&
              sccb.WriteReg(addr_, RegRhs1 + 1, rb1[1]) &&
              sccb.WriteReg(addr_, RegRhs1 + 2, rb1[2]);
    RETURN_IF_FALSE(sccb.WriteReg(addr_, RegHold, 0));
    RETURN_IF_FALSE(ok);

    hdrLongUs_ = longUs;
    hdrShortUs_ = shortUs;
    return true;
}

bool Imx662::SetStream(bool on)
{
    if (on) {
        RETURN_IF_FALSE(sccb.WriteReg(addr_, RegMode, 0x00));
        HAL_Delay(30);
        RETURN_IF_FALSE(sccb.WriteReg(addr_, RegXmsta, 0x00));
        return true;
    }

    RETURN_IF_FALSE(sccb.WriteReg(addr_, RegMode, 0x01));
    HAL_Delay(30);
    RETURN_IF_FALSE(sccb.WriteReg(addr_, RegXmsta, 0x01));
    return true;
}

bool Imx662::SetExposure(uint32_t us)
{
    if (hdr_)
        return true;
    uint32_t lines =
        (uint32_t)(((uint64_t)us * LinesPerMsNum + LinesPerMsDen / 2u) / LinesPerMsDen);
    if (lines < 1)
        lines = 1;

    uint32_t vmax = 0;
    RETURN_IF_FALSE(ReadVmax(vmax));
    RETURN_IF_TRUE(lines >= vmax); // защита от underflow

    uint32_t shr = (vmax - lines) & ~1u; // SHR0 должен быть кратен 2
    RETURN_IF_TRUE(shr < ShrMin);

    RETURN_IF_FALSE(sccb.WriteReg(addr_, RegHold, 1));
    uint8_t sb[3] = {uint8_t(shr), uint8_t(shr >> 8), uint8_t(shr >> 16)};
    bool ok = sccb.WriteReg(addr_, RegShr + 0, sb[0]) && sccb.WriteReg(addr_, RegShr + 1, sb[1]) &&
              sccb.WriteReg(addr_, RegShr + 2, sb[2]);
    RETURN_IF_FALSE(sccb.WriteReg(addr_, RegHold, 0));
    RETURN_IF_FALSE(ok);

    lastExposureUs = us;
    return true;
}

bool Imx662::SetGain(uint32_t mDb)
{
    CLAMP_VALUE(mDb, 0u, GainMaxMdb);
    uint16_t code = uint16_t(mDb / 300u);
    CLAMP_VALUE(code, uint16_t(0), GainMaxCode);

    RETURN_IF_FALSE(sccb.WriteReg(addr_, RegHold, 1));
    uint8_t gb[2] = {uint8_t(code), uint8_t((code >> 8) & 0x07u)};
    bool ok = sccb.WriteReg(addr_, RegGain + 0, gb[0]) && sccb.WriteReg(addr_, RegGain + 1, gb[1]);
    RETURN_IF_FALSE(sccb.WriteReg(addr_, RegHold, 0));
    RETURN_IF_FALSE(ok);

    lastGainMdb = mDb;
    return true;
}

bool Imx662::SetExposureGain(uint32_t us, uint32_t mDb)
{
    if (hdr_) {
        (void)us;
        return SetGain(mDb);
    }
    uint32_t lines =
        (uint32_t)(((uint64_t)us * LinesPerMsNum + LinesPerMsDen / 2u) / LinesPerMsDen);
    if (lines < 1)
        lines = 1;

    uint32_t vmax = 0;
    RETURN_IF_FALSE(ReadVmax(vmax));
    RETURN_IF_TRUE(lines >= vmax);

    uint32_t shr = (vmax - lines) & ~1u;
    RETURN_IF_TRUE(shr < ShrMin);

    CLAMP_VALUE(mDb, 0u, GainMaxMdb);
    uint16_t code = uint16_t(mDb / 300u);
    CLAMP_VALUE(code, uint16_t(0), GainMaxCode);

    RETURN_IF_FALSE(sccb.WriteReg(addr_, RegHold, 1));

    uint8_t sb[3] = {uint8_t(shr), uint8_t(shr >> 8), uint8_t(shr >> 16)};
    uint8_t gb[2] = {uint8_t(code), uint8_t((code >> 8) & 0x07u)};
    bool ok = sccb.WriteReg(addr_, RegShr + 0, sb[0]) && sccb.WriteReg(addr_, RegShr + 1, sb[1]) &&
              sccb.WriteReg(addr_, RegShr + 2, sb[2]) && sccb.WriteReg(addr_, RegGain + 0, gb[0]) &&
              sccb.WriteReg(addr_, RegGain + 1, gb[1]);
    RETURN_IF_FALSE(sccb.WriteReg(addr_, RegHold, 0));
    RETURN_IF_FALSE(ok);

    lastExposureUs = us;
    lastGainMdb = mDb;
    return true;
}

bool Imx662::WriteTable(const imx662::Reg *regs, uint16_t n)
{
    RETURN_IF_NULL(regs);
    for (uint16_t i = 0; i < n; i++) {
        RETURN_IF_FALSE(sccb.WriteReg(addr_, regs[i].addr, regs[i].val));
    }
    return true;
}
