#pragma once
#include "i2c.h"
#include "stm32n6xx_hal_def.h"
#include "stm32n6xx_hal_i2c.h"

template <I2C_HandleTypeDef *Handle> class I2c {
  public:
    static void Init(uint32_t timeoutMs = HAL_MAX_DELAY)
    {
        MX_I2C1_Init();
        timeout = timeoutMs;
    }

    static bool Write(uint16_t addr, uint8_t *data, uint16_t size)
    {
        return (HAL_I2C_Master_Transmit(Handle, addr, data, size, timeout) == HAL_OK);
    }

    static bool Read(uint16_t addr, uint8_t *data, uint16_t size)
    {
        return (HAL_I2C_Master_Receive(Handle, addr, data, size, timeout) == HAL_OK);
    }

    static bool WriteMem(uint16_t addr, uint16_t reg, uint8_t *data, uint16_t size)
    {
        return (HAL_I2C_Mem_Write(Handle, addr, reg, I2C_MEMADD_SIZE_16BIT, data, size, timeout) ==
                HAL_OK);
    }

    static bool ReadMem(uint16_t addr, uint16_t reg, uint8_t *data, uint16_t size)
    {
        return (HAL_I2C_Mem_Read(Handle, addr, reg, I2C_MEMADD_SIZE_16BIT, data, size, timeout) ==
                HAL_OK);
    }

  private:
    static inline uint32_t timeout = HAL_MAX_DELAY;
};

using I2c1 = I2c<&hi2c1>;