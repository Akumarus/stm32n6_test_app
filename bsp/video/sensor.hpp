#pragma once
#include "../hal/core/isp_base.hpp"
#include "../sccb/sccb.hpp"
#include <cstdint>

class Imx335;
class Imx662;

class Sensor {
  public:
    virtual ~Sensor() = default;

    static Sensor *Detect(ISccb &sccb);

    virtual bool Init() = 0;
    virtual bool SetMode(uint8_t mode, uint8_t bits = 10) = 0;
    virtual bool SetStream(bool on) = 0;
    virtual bool SetExposure(uint32_t us) = 0;
    virtual bool SetGain(uint32_t mDb) = 0;
    virtual bool SetExposureGain(uint32_t us, uint32_t mDb) = 0;
    virtual uint32_t GainMdb() const = 0;
    /* Включает/выключает аппаратный HDR (Clear HDR/DOL) для следующего SetMode. */
    virtual bool SetHdr(bool on) = 0;
    /* Экспозиции двух кадров аппаратного HDR: длинная и короткая, мкс. */
    virtual bool SetHdrExposure(uint32_t longUs, uint32_t shortUs) = 0;
    virtual bool HdrSupported() const = 0;

    virtual const char *Name() const = 0;
    virtual IspTypes::Inp BayerPattern() const = 0;
    virtual uint32_t LinkBitrateMbps() const = 0;
    virtual SensorModeGeometry ModeGeometry(uint8_t sensorMode) const = 0;
};
