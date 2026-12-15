#pragma once
#include "isccb.hpp"
#include "i2c.hpp"

template <class Bus> class Sccb : public ISccb {
  public:
    explicit Sccb(Bus &bus) : bus_(bus) {}

    bool Write(uint16_t addr, uint16_t reg, uint8_t *data, uint32_t size = 1) override
    {
        return bus_.writeMem(addr, reg, data, uint16_t(size));
    }
    bool Read(uint16_t addr, uint16_t reg, uint8_t *data, uint32_t size = 1) override
    {
        return bus_.readMem(addr, reg, data, uint16_t(size));
    }

  private:
    Bus &bus_;
};

using Sccb1 = Sccb<I2c1>;
