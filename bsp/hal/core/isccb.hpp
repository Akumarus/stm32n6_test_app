#pragma once
#include <cstdint>

class ISccb {
  public:
    virtual bool Write(uint16_t addr, uint16_t reg, uint8_t &data) = 0;
    virtual bool Read(uint16_t addr, uint16_t reg, uint8_t &data) = 0;
};