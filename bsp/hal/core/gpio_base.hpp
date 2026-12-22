#pragma once

#include <cstdint>

enum class GpioMode : uint8_t {
    Input,
    OutputPushPull,
    OutputOpenDrain,
    AlternatePushPull,
    AlternateOpenDrain,
    Analog,
};

enum class GpioPull : uint8_t {
    None,
    Up,
    Down,
};

enum class GpioSpeed : uint8_t {
    Low,
    Medium,
    High,
    VeryHigh,
};

enum class GpioLvl : uint8_t {
    Low,
    High,
};

template <class Derived>
class GpioBase {
  public:
    GpioBase() = delete;
    ~GpioBase() = delete;

    static void Init(GpioMode mode = GpioMode::OutputPushPull, GpioPull pull = GpioPull::None,
                     GpioSpeed speed = GpioSpeed::Low, uint8_t alternate = 0)
    {
        Derived::Init(mode, pull, speed, alternate);
    }
    static bool Read() { return Derived::readImpl(); }
    static void Toggle() { Derived::toggleImpl(); }
    static void Write(GpioLvl level) { Derived::writeImpl(level); }
};
