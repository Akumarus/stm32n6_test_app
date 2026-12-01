#pragma once
#include "i2c.hpp"

class Sccb {
  public:
    Sccb(uint16_t addr) : addr(addr) {}
    bool WriteReg(uint16_t reg, uint8_t &data);
    bool ReadReg(uint16_t reg, uint8_t &data);

  private:
    uint16_t addr;
};