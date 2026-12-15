#pragma once
#include <cstdint>

template <class Derived>
class I2cBase {
  public:
    I2cBase() = default;
    ~I2cBase() = default;

    bool init() { return self().initImpl(); }
    bool write(uint16_t addr, uint8_t *data, uint16_t size)
    {
        return self().writeImpl(addr, data, size);
    }
    bool read(uint16_t addr, uint8_t *data, uint16_t size)
    {
        return self().readImpl(addr, data, size);
    }
    bool writeMem(uint16_t addr, uint16_t reg, uint8_t *data, uint16_t size)
    {
        return self().writeMemImpl(addr, reg, data, size);
    }
    bool readMem(uint16_t addr, uint16_t reg, uint8_t *data, uint16_t size)
    {
        return self().readMemImpl(addr, reg, data, size);
    }

  private:
    Derived &self() { return static_cast<Derived &>(*this); }
    const Derived &self() const { return static_cast<const Derived &>(*this); }
};
