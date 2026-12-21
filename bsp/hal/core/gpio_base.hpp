#pragma once
#include <cstdint>

class Gpio {
  public:
    bool read();
    void write(bool state);
    void toggle();

  private:
    uint32_t pin;
};