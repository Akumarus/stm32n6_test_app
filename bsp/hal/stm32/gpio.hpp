#pragma once

#include "gpio.h"
#include "gpio_base.hpp"
#include "stm32n6xx_hal_gpio.h"

template <GPIO_TypeDef *Port, uint32_t Pin>
class Gpio : public GpioBase<Gpio<Port, Pin>> {
  public:
    Gpio() = delete;
    ~Gpio() = delete;

    static void Init(GpioMode mode = GpioMode::OutputPushPull, GpioPull pull = GpioPull::None,
                     GpioSpeed speed = GpioSpeed::Low)
    {
        GPIO_InitTypeDef config = {0};
        config.Pin = Pin;
        config.Mode = HalMode(mode);
        config.Pull = HalPull(pull);
        config.Speed = HalSpeed(speed);
        HAL_GPIO_Init(Port, &config);
    }

    static bool readImpl() { return HAL_GPIO_ReadPin(Port, Pin) == GPIO_PIN_SET; }
    static void toggleImpl() { HAL_GPIO_TogglePin(Port, Pin); }
    static void writeImpl(bool state)
    {
        HAL_GPIO_WritePin(Port, Pin, static_cast<GPIO_PinState>(state));
    }

  private:
    static constexpr uint32_t HalMode(GpioMode mode)
    {
        switch (mode) {
        case GpioMode::Input:
            return GPIO_MODE_INPUT;
        case GpioMode::OutputPushPull:
            return GPIO_MODE_OUTPUT_PP;
        case GpioMode::OutputOpenDrain:
            return GPIO_MODE_OUTPUT_OD;
        case GpioMode::AlternatePushPull:
            return GPIO_MODE_AF_PP;
        case GpioMode::AlternateOpenDrain:
            return GPIO_MODE_AF_OD;
        case GpioMode::Analog:
            return GPIO_MODE_ANALOG;
        }
        return GPIO_MODE_INPUT;
    }

    static constexpr uint32_t HalPull(GpioPull pull)
    {
        switch (pull) {
        case GpioPull::None:
            return GPIO_NOPULL;
        case GpioPull::Up:
            return GPIO_PULLUP;
        case GpioPull::Down:
            return GPIO_PULLDOWN;
        }
        return GPIO_NOPULL;
    }

    static constexpr uint32_t HalSpeed(GpioSpeed speed)
    {
        switch (speed) {
        case GpioSpeed::Low:
            return GPIO_SPEED_FREQ_LOW;
        case GpioSpeed::Medium:
            return GPIO_SPEED_FREQ_MEDIUM;
        case GpioSpeed::High:
            return GPIO_SPEED_FREQ_HIGH;
        case GpioSpeed::VeryHigh:
            return GPIO_SPEED_FREQ_VERY_HIGH;
        }
        return GPIO_SPEED_FREQ_LOW;
    }
};
