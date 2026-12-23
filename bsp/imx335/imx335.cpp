#include "imx335.hpp"

bool Imx335::Probe(ISccb &sccb, uint16_t &addr)
{
    uint8_t id = 0xFF;
    RETURN_IF_FALSE(sccb.Read(Addr, RegId, &id));
    RETURN_IF_TRUE(id != ChipId);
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

bool Imx335::Init()
{
    return SetMode(0, 10);
}

bool Imx335::SetMode(uint8_t mode, uint8_t bits)
{
    bool res = WriteTable(imx335::Res2592x1944,
                          sizeof(imx335::Res2592x1944) / sizeof(imx335::Res2592x1944[0]));

    if (mode != 0) {
        /* 2x2 binning: 1312x972, строка короче в 2 раза */
        res = WriteTable(imx335::ResBinning1312x972, sizeof(imx335::ResBinning1312x972) /
                                                         sizeof(imx335::ResBinning1312x972[0])) &&
              res;
        res = WriteTable(imx335::VmaxBinning,
                         sizeof(imx335::VmaxBinning) / sizeof(imx335::VmaxBinning[0])) &&
              res;
        linesPerMs = 270; /* 9000 строк / 33.3 мс */
        currentMode = 1;
    } else {
        res =
            WriteTable(imx335::VmaxFull, sizeof(imx335::VmaxFull) / sizeof(imx335::VmaxFull[0])) &&
            res;
        linesPerMs = 135; /* 4500 строк / 33.3 мс */
        currentMode = 0;
    }

    if (bits == 12) {
        res = WriteTable(imx335::Mode2Lane12bit,
                         sizeof(imx335::Mode2Lane12bit) / sizeof(imx335::Mode2Lane12bit[0])) &&
              res;
        bitDepth = 12;
    } else {
        res = WriteTable(imx335::Mode2Lane10bit,
                         sizeof(imx335::Mode2Lane10bit) / sizeof(imx335::Mode2Lane10bit[0])) &&
              res;
        bitDepth = 10;
    }

    HAL_Delay(20);

    /* После смены режима восстанавливаем последние экспозицию и усиление */
    SetExposure(lastExposureUs);
    SetGain(lastGainMdb);

    return res;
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

    // VMAX — little-endian: 0x3030 младший байт, 0x3032 старший
    uint8_t vb[3];
    if (!sccb.Read(Addr, RegVmax + 0, &vb[0], 1))
        return false;
    if (!sccb.Read(Addr, RegVmax + 1, &vb[1], 1))
        return false;
    if (!sccb.Read(Addr, RegVmax + 2, &vb[2], 1))
        return false;
    uint32_t vmax = (uint32_t)vb[0] | ((uint32_t)vb[1] << 8) | ((uint32_t)vb[2] << 16);

    if (lines >= vmax)
        return false; // защита от underflow
    uint32_t shr = vmax - lines;
    if (shr < 9)
        return false;

    // HOLD = 1
    uint8_t hold = 1;
    if (!sccb.Write(Addr, RegHold, &hold, 1))
        return false;

    // SHR — little-endian: 0x3058 младший байт, 0x305A старший
    uint8_t sb[3] = {uint8_t(shr), uint8_t(shr >> 8), uint8_t(shr >> 16)};
    if (!sccb.Write(Addr, RegShr + 0, &sb[0], 1))
        return false;
    if (!sccb.Write(Addr, RegShr + 1, &sb[1], 1))
        return false;
    if (!sccb.Write(Addr, RegShr + 2, &sb[2], 1))
        return false;

    // HOLD = 0
    hold = 0;
    if (!sccb.Write(Addr, RegHold, &hold, 1))
        return false;

    lastExposureUs = us;
    return true;
}

bool Imx335::SetGain(uint32_t mDb)
{
    // Аналоговое усиление: 0..30 дБ шагом 0.3 дБ (код 0..100)
    if (mDb > 30000)
        mDb = 30000;
    uint8_t code = uint8_t(mDb / 300);

    uint8_t hold = 1;
    if (!sccb.Write(Addr, RegHold, &hold, 1))
        return false;

    if (!sccb.Write(Addr, RegGain, &code, 1))
        return false;

    hold = 0;
    if (!sccb.Write(Addr, RegHold, &hold, 1))
        return false;

    lastGainMdb = mDb;
    return true;
}

bool Imx335::SetExposureGain(uint32_t us, uint32_t mDb)
{
    /* Экспозиция и усиление в одном HOLD-окне, чтобы не было промежуточного
       кадра с несогласованными настройками (важно для авто-экспозиции). */
    uint32_t lines = (uint32_t)(((uint64_t)us * linesPerMs + 500u) / 1000u);

    uint8_t vb[3];
    if (!sccb.Read(Addr, RegVmax + 0, &vb[0], 1))
        return false;
    if (!sccb.Read(Addr, RegVmax + 1, &vb[1], 1))
        return false;
    if (!sccb.Read(Addr, RegVmax + 2, &vb[2], 1))
        return false;
    uint32_t vmax = (uint32_t)vb[0] | ((uint32_t)vb[1] << 8) | ((uint32_t)vb[2] << 16);

    if (lines >= vmax)
        return false;
    uint32_t shr = vmax - lines;
    if (shr < 9)
        return false;

    if (mDb > 30000)
        mDb = 30000;
    uint8_t code = uint8_t(mDb / 300);

    uint8_t hold = 1;
    if (!sccb.Write(Addr, RegHold, &hold, 1))
        return false;

    uint8_t sb[3] = {uint8_t(shr), uint8_t(shr >> 8), uint8_t(shr >> 16)};
    if (!sccb.Write(Addr, RegShr + 0, &sb[0], 1))
        return false;
    if (!sccb.Write(Addr, RegShr + 1, &sb[1], 1))
        return false;
    if (!sccb.Write(Addr, RegShr + 2, &sb[2], 1))
        return false;
    if (!sccb.Write(Addr, RegGain, &code, 1))
        return false;

    hold = 0;
    if (!sccb.Write(Addr, RegHold, &hold, 1))
        return false;

    lastExposureUs = us;
    lastGainMdb = mDb;
    return true;
}

bool Imx335::WriteTable(const imx335::Reg *regs, uint16_t n)
{
    for (uint16_t i = 0; i < n; i++) {
        uint8_t v = regs[i].val;
        if (!sccb.Write(Addr, regs[i].addr, &v))
            return false;
    }
    return true;
}

bool Imx335::EnableTestPattern(uint8_t mode)
{
    sccb.Write(Addr, 0x329E, &mode);
    static constexpr imx335::Reg en[] = {
        {0x3148, 0x10}, {0x3280, 0x00}, {0x329C, 0x01}, {0x32A0, 0x11},
        {0x3302, 0x00}, {0x3303, 0x00}, {0x336C, 0x00},
    };
    return WriteTable(en, sizeof(en) / sizeof(en[0]));
}