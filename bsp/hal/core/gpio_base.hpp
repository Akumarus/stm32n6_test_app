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

template <class Derived>
class GpioBase {
  public:
    GpioBase() = delete;
    ~GpioBase() = delete;

    static void Init(GpioMode mode = GpioMode::OutputPushPull, GpioPull pull = GpioPull::None,
                     GpioSpeed speed = GpioSpeed::Low)
    {
        Derived::Init(mode, pull, speed);
    }
    static bool Read() { return Derived::readImpl(); }
    static void Toggle() { Derived::toggleImpl(); }
    static void Write(bool state) { Derived::writeImpl(state); }
};
