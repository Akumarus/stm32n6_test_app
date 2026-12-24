#include "imx335.hpp"

bool Imx335::Probe(ISccb &sccb, uint16_t &addr)
{
    uint8_t id = 0xFF;
    RETURN_IF_FALSE(sccb.Read(Addr, RegId, &id));
    RETURN_IF_FALSE(id == ChipId);
    addr = Addr;
    return true;
}

uint32_t Imx335::LinkBitrateMbps() const
{
    return 1600;
}

SensorModeGeometry Imx335::ModeGeometry(uint8_t sensorMode) const
{
    return sensorMode ? BinnGeometry : FullGeometry;
}

bool Imx335::ReadVmax(uint32_t &vmax)
{
    uint8_t vb[3];
    RETURN_IF_FALSE(sccb.Read(Addr, RegVmax + 0, &vb[0], 1));
    RETURN_IF_FALSE(sccb.Read(Addr, RegVmax + 1, &vb[1], 1));
    RETURN_IF_FALSE(sccb.Read(Addr, RegVmax + 2, &vb[2], 1));
    vmax = (uint32_t)vb[0] | ((uint32_t)vb[1] << 8) | ((uint32_t)vb[2] << 16);
    return true;
}

bool Imx335::Init()
{
    return SetMode(0, 10);
}

bool Imx335::SetMode(uint8_t mode, uint8_t bits)
{
    RETURN_IF_TRUE(mode > 1);
    RETURN_IF_TRUE(bits != 10 && bits != 12);

    RETURN_IF_FALSE(WriteTable(imx335::Res2592x1944,
                               sizeof(imx335::Res2592x1944) / sizeof(imx335::Res2592x1944[0])));

    if (mode != 0) {
        /* 2x2 binning: 1312x972, строка короче в 2 раза */
        RETURN_IF_FALSE(
            WriteTable(imx335::ResBinning1312x972,
                       sizeof(imx335::ResBinning1312x972) / sizeof(imx335::ResBinning1312x972[0])));
        RETURN_IF_FALSE(WriteTable(imx335::VmaxBinning,
                                   sizeof(imx335::VmaxBinning) / sizeof(imx335::VmaxBinning[0])));
        linesPerMs = 270; /* 9000 строк / 33.3 мс */
        currentMode = 1;
    } else {
        RETURN_IF_FALSE(
            WriteTable(imx335::VmaxFull, sizeof(imx335::VmaxFull) / sizeof(imx335::VmaxFull[0])));
        linesPerMs = 135; /* 4500 строк / 33.3 мс */
        currentMode = 0;
    }

    if (bits == 12) {
        RETURN_IF_FALSE(WriteTable(imx335::Mode2Lane12bit, sizeof(imx335::Mode2Lane12bit) /
                                                               sizeof(imx335::Mode2Lane12bit[0])));
        bitDepth = 12;
    } else {
        RETURN_IF_FALSE(WriteTable(imx335::Mode2Lane10bit, sizeof(imx335::Mode2Lane10bit) /
                                                               sizeof(imx335::Mode2Lane10bit[0])));
        bitDepth = 10;
    }

    HAL_Delay(20);

    /* После смены режима восстанавливаем последние экспозицию и усиление */
    RETURN_IF_FALSE(SetExposure(lastExposureUs));
    RETURN_IF_FALSE(SetGain(lastGainMdb));
    return true;
}

uint32_t Imx335::ReadId()
{
    uint8_t data = 0xFF;
    sccb.Read(Addr, RegId, &data);
    return data;
}

bool Imx335::SetStream(bool on)
{
    uint8_t data = on ? 0x00 : 0x01;
    return sccb.Write(Addr, RegMode, &data);
}

bool Imx335::SetExposure(uint32_t us)
{
    // Строки считаем целочисленно; linesPerMs зависит от режима сенсора,
    // чтобы 10 мс давали целое число строк (антифликер 50 Гц).
    uint32_t lines = (uint32_t)(((uint64_t)us * linesPerMs + 500u) / 1000u);

    uint32_t vmax = 0;
    RETURN_IF_FALSE(ReadVmax(vmax));
    RETURN_IF_TRUE(lines >= vmax); // защита от underflow
    uint32_t shr = vmax - lines;
    RETURN_IF_TRUE(shr < ShrMin);
    uint8_t hold = 1;
    RETURN_IF_FALSE(sccb.Write(Addr, RegHold, &hold, 1));
    uint8_t sb[3] = {uint8_t(shr), uint8_t(shr >> 8), uint8_t(shr >> 16)};
    bool ok = sccb.Write(Addr, RegShr + 0, &sb[0], 1) && sccb.Write(Addr, RegShr + 1, &sb[1], 1) &&
              sccb.Write(Addr, RegShr + 2, &sb[2], 1);
    hold = 0;
    RETURN_IF_FALSE(sccb.Write(Addr, RegHold, &hold, 1));
    RETURN_IF_FALSE(ok);

    lastExposureUs = us;
    return true;
}

bool Imx335::SetGain(uint32_t mDb)
{
    CLAMP_VALUE(mDb, 0u, GainMaxMdb);
    uint8_t code = uint8_t(mDb / 300);
    CLAMP_VALUE(code, uint8_t(0), GainMaxCode);

    uint8_t hold = 1;
    RETURN_IF_FALSE(sccb.Write(Addr, RegHold, &hold, 1));
    bool ok = sccb.Write(Addr, RegGain, &code, 1);

    hold = 0;
    RETURN_IF_FALSE(sccb.Write(Addr, RegHold, &hold, 1));
    RETURN_IF_FALSE(ok);

    lastGainMdb = mDb;
    return true;
}

bool Imx335::SetExposureGain(uint32_t us, uint32_t mDb)
{
    /* Экспозиция и усиление в одном HOLD-окне, чтобы не было промежуточного
       кадра с несогласованными настройками (важно для авто-экспозиции). */
    uint32_t lines = (uint32_t)(((uint64_t)us * linesPerMs + 500u) / 1000u);

    uint32_t vmax = 0;
    RETURN_IF_FALSE(ReadVmax(vmax));
    RETURN_IF_TRUE(lines >= vmax);
    uint32_t shr = vmax - lines;
    RETURN_IF_TRUE(shr < ShrMin);

    CLAMP_VALUE(mDb, 0u, GainMaxMdb);
    uint8_t code = uint8_t(mDb / 300);
    CLAMP_VALUE(code, uint8_t(0), GainMaxCode);

    uint8_t hold = 1;
    RETURN_IF_FALSE(sccb.Write(Addr, RegHold, &hold, 1));

    uint8_t sb[3] = {uint8_t(shr), uint8_t(shr >> 8), uint8_t(shr >> 16)};
    bool ok = sccb.Write(Addr, RegShr + 0, &sb[0], 1) && sccb.Write(Addr, RegShr + 1, &sb[1], 1) &&
              sccb.Write(Addr, RegShr + 2, &sb[2], 1) && sccb.Write(Addr, RegGain, &code, 1);

    hold = 0;
    RETURN_IF_FALSE(sccb.Write(Addr, RegHold, &hold, 1));
    RETURN_IF_FALSE(ok);

    lastExposureUs = us;
    lastGainMdb = mDb;
    return true;
}

bool Imx335::WriteTable(const imx335::Reg *regs, uint16_t n)
{
    RETURN_IF_NULL(regs);
    for (uint16_t i = 0; i < n; i++) {
        uint8_t v = regs[i].val;
        RETURN_IF_FALSE(sccb.Write(Addr, regs[i].addr, &v));
    }
    return true;
}

bool Imx335::EnableTestPattern(uint8_t mode)
{
    RETURN_IF_FALSE(sccb.Write(Addr, 0x329E, &mode));
    static constexpr imx335::Reg en[] = {
        {0x3148, 0x10}, {0x3280, 0x00}, {0x329C, 0x01}, {0x32A0, 0x11},
        {0x3302, 0x00}, {0x3303, 0x00}, {0x336C, 0x00},
    };
    return WriteTable(en, sizeof(en) / sizeof(en[0]));
}
