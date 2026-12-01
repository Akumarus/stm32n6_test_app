#include "sccb.hpp"

bool Sccb::WriteReg(uint16_t reg, uint8_t &data) { return I2c1::WriteMem(addr, reg, &data, 1); }

bool Sccb::ReadReg(uint16_t reg, uint8_t &data) { return I2c1::ReadMem(addr, reg, &data, 1); }