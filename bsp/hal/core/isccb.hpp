#pragma once
#include <cstdint>

class ISccb {
  public:
    virtual bool Write(uint16_t addr, uint16_t reg, uint8_t *data, uint32_t size = 1) = 0;
    virtual bool Read(uint16_t addr, uint16_t reg, uint8_t *data, uint32_t size = 1) = 0;
};