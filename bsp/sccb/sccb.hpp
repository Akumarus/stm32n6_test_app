#pragma once
#include "core/isccb.hpp"
#include "i2c.hpp"
#include "isccb.hpp"

template <class Bus> class Sccb : public ISccb {
  public:
    explicit constexpr Sccb() { Bus::Init(); }

    bool Write(uint16_t addr, uint16_t reg, uint8_t *data, uint32_t size = 1) override
    {
        return Bus::WriteMem(addr, reg, data, size);
    }
    bool Read(uint16_t addr, uint16_t reg, uint8_t *data, uint32_t size = 1) override
    {
        return Bus::ReadMem(addr, reg, data, size);
    }
};

using Sccb1 = Sccb<I2c1>;