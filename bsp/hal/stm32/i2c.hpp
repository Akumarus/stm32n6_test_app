#pragma once
#include "../../macro.hpp"
#include "i2c.h"
#include "i2c_base.hpp"
#include "stm32n6xx_hal_def.h"
#include "stm32n6xx_hal_i2c.h"
#include <cstdint>

template <I2C_HandleTypeDef *Handle>
class I2c : public I2cBase<I2c<Handle>> {
    friend class I2cBase<I2c<Handle>>;

  public:
    constexpr I2c(uint32_t timeoutMs = HAL_MAX_DELAY) : timeout(timeoutMs) {}

  private:
    bool initImpl()
    {
        RETURN_IF_NULL(Handle);
        MX_I2C1_Init();
        return true;
    }

    bool writeImpl(uint16_t addr, uint8_t *data, uint16_t size)
    {
        RETURN_IF_NULL(Handle);
        RETURN_IF_NULL(data);
        return HAL_I2C_Master_Transmit(Handle, addr, data, size, timeout) == HAL_OK;
    }

    bool readImpl(uint16_t addr, uint8_t *data, uint16_t size)
    {
        RETURN_IF_NULL(Handle);
        RETURN_IF_NULL(data);
        return HAL_I2C_Master_Receive(Handle, addr, data, size, timeout) == HAL_OK;
    }

    bool writeMemImpl(uint16_t addr, uint16_t reg, uint8_t *data, uint16_t size)
    {
        RETURN_IF_NULL(Handle);
        RETURN_IF_NULL(data);
        return HAL_I2C_Mem_Write(Handle, addr, reg, I2C_MEMADD_SIZE_16BIT, data, size, timeout) ==
               HAL_OK;
    }

    bool readMemImpl(uint16_t addr, uint16_t reg, uint8_t *data, uint16_t size)
    {
        RETURN_IF_NULL(Handle);
        RETURN_IF_NULL(data);
        return HAL_I2C_Mem_Read(Handle, addr, reg, I2C_MEMADD_SIZE_16BIT, data, size, timeout) ==
               HAL_OK;
    }

    uint32_t timeout;
};

using I2c1 = I2c<&hi2c1>;
