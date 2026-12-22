#pragma once
#include "stm32n657.hpp"
#include <cstdint>

/* Тачскрин GT911 на STM32N6570-DK: I2C2 (PD14 SCL / PD4 SDA),
   сброс PE1 (общий с LCD), INT PQ4. Опрос без EXTI — по I2C. */
class Touch {
  public:
    struct Point
    {
        uint16_t x = 0;
        uint16_t y = 0;
        bool pressed = false;
    };

    static bool Init()
    {
        InitPins();

        /* Адрес GT911 выбирается уровнем INT на фронте сброса:
           INT=0 -> 0x5D (7-bit), INT=1 -> 0x14. */
        GpioQ04::Init(GpioMode::OutputPushPull, GpioPull::None, GpioSpeed::Low);
        GpioQ04::Write(GpioLvl::Low);
        GpioE01::Init(GpioMode::OutputPushPull, GpioPull::None, GpioSpeed::Low);
        GpioE01::Write(GpioLvl::Low);
        HAL_Delay(20);
        GpioE01::Write(GpioLvl::High);
        HAL_Delay(120);
        GpioQ04::Init(GpioMode::Input, GpioPull::None, GpioSpeed::Low);

        if (!InitI2c())
            return false;

        if (Probe(0xBAu))
            address_ = 0xBAu;
        else if (Probe(0x28u))
            address_ = 0x28u;
        else
            return false;

        /* Сбросить возможный мусор в статусе. */
        uint8_t zero = 0;
        writeReg(0x814Eu, &zero, 1);
        return true;
    }

    static bool IsReady() { return address_ != 0; }

    /* Возвращает true, если пришло новое состояние от контроллера. */
    static bool Poll(Point &point)
    {
        if (address_ == 0)
            return false;

        uint8_t status = 0;
        if (!readReg(0x814Eu, &status, 1))
            return false;
        if ((status & 0x80u) == 0)
            return false;

        const uint8_t count = status & 0x0Fu;
        if (count > 0) {
            uint8_t data[6] = {};
            if (!readReg(0x8150u, data, 6))
                return false;
            point.x = uint16_t(data[0] | ((data[1] & 0x0Fu) << 8));
            point.y = uint16_t(data[2] | ((data[3] & 0x0Fu) << 8));
            if (point.x >= 800)
                point.x = 799;
            if (point.y >= 480)
                point.y = 479;
            point.pressed = true;
        } else {
            point.pressed = false;
        }

        uint8_t zero = 0;
        writeReg(0x814Eu, &zero, 1);
        return true;
    }

  private:
    static inline I2C_HandleTypeDef hi2c2_ = {};
    static inline uint16_t address_ = 0;

    static void InitPins()
    {
        __HAL_RCC_GPIOD_CLK_ENABLE();
        __HAL_RCC_GPIOE_CLK_ENABLE();
        __HAL_RCC_GPIOQ_CLK_ENABLE();

        GpioD14::Init(GpioMode::AlternateOpenDrain, GpioPull::None, GpioSpeed::High, GPIO_AF4_I2C2);
        GpioD04::Init(GpioMode::AlternateOpenDrain, GpioPull::None, GpioSpeed::High, GPIO_AF4_I2C2);
    }

    static bool InitI2c()
    {
        RCC_PeriphCLKInitTypeDef rcc = {};
        rcc.PeriphClockSelection = RCC_PERIPHCLK_I2C2;
        rcc.I2c2ClockSelection = RCC_I2C2CLKSOURCE_PCLK1;
        if (HAL_RCCEx_PeriphCLKConfig(&rcc) != HAL_OK)
            return false;

        __HAL_RCC_I2C2_CLK_ENABLE();
        __HAL_RCC_I2C2_FORCE_RESET();
        __HAL_RCC_I2C2_RELEASE_RESET();

        hi2c2_.Instance = I2C2;
        hi2c2_.Init.Timing = 0x30C0EDFFu;
        hi2c2_.Init.OwnAddress1 = 0;
        hi2c2_.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
        hi2c2_.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
        hi2c2_.Init.OwnAddress2 = 0;
        hi2c2_.Init.OwnAddress2Masks = I2C_OA2_NOMASK;
        hi2c2_.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
        hi2c2_.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;

        if (HAL_I2C_Init(&hi2c2_) != HAL_OK)
            return false;
        if (HAL_I2CEx_ConfigAnalogFilter(&hi2c2_, I2C_ANALOGFILTER_ENABLE) != HAL_OK)
            return false;
        if (HAL_I2CEx_ConfigDigitalFilter(&hi2c2_, 0) != HAL_OK)
            return false;
        return true;
    }

    static bool Probe(uint16_t addr)
    {
        uint8_t id[3] = {};
        if (HAL_I2C_Mem_Read(&hi2c2_, addr, 0x8140u, I2C_MEMADD_SIZE_16BIT, id, 3, 50) != HAL_OK)
            return false;
        return true;
    }

    static bool readReg(uint16_t reg, uint8_t *data, uint16_t len)
    {
        return HAL_I2C_Mem_Read(&hi2c2_, address_, reg, I2C_MEMADD_SIZE_16BIT, data, len, 50) ==
               HAL_OK;
    }

    static bool writeReg(uint16_t reg, uint8_t *data, uint16_t len)
    {
        return HAL_I2C_Mem_Write(&hi2c2_, address_, reg, I2C_MEMADD_SIZE_16BIT, data, len, 50) ==
               HAL_OK;
    }
};
