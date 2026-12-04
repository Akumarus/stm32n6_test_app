#include "psram.hpp"
#include "xspi.h"

#define RETURN_IF_FALSE(expr)                                                                      \
    do {                                                                                           \
        if (!(expr)) {                                                                             \
            return false;                                                                          \
        }                                                                                          \
    } while (0)

bool Psram::Init(void)
{
    MX_XSPI1_Init();
    RETURN_IF_FALSE(RegConfigure());
    HAL_XSPI_SetClockPrescaler(&hxspi1, 0);
    RETURN_IF_FALSE(MemConfigure());

    return 1;
}

bool Psram::ReadReg(uint32_t address, uint8_t value[2], uint32_t latancy)
{
    XSPI_RegularCmdTypeDef cmd = {0};
    cmd.OperationType = HAL_XSPI_OPTYPE_COMMON_CFG;
    cmd.Instruction = CmdReadReg;
    cmd.InstructionMode = HAL_XSPI_INSTRUCTION_8_LINES;
    cmd.InstructionWidth = HAL_XSPI_INSTRUCTION_8_BITS;
    cmd.InstructionDTRMode = HAL_XSPI_INSTRUCTION_DTR_DISABLE;
    cmd.Address = address;
    cmd.AddressMode = HAL_XSPI_ADDRESS_8_LINES;
    cmd.AddressWidth = HAL_XSPI_ADDRESS_32_BITS;
    cmd.AddressDTRMode = HAL_XSPI_ADDRESS_DTR_ENABLE;
    cmd.AlternateBytesMode = HAL_XSPI_ALT_BYTES_NONE;
    cmd.DataMode = HAL_XSPI_DATA_8_LINES;
    cmd.DataLength = 2;
    cmd.DataDTRMode = HAL_XSPI_DATA_DTR_ENABLE;
    cmd.DummyCycles = latancy;
    cmd.DQSMode = HAL_XSPI_DQS_DISABLE;
    RETURN_IF_FALSE(HAL_XSPI_Command(&hxspi1, &cmd, HAL_XSPI_TIMEOUT_DEFAULT_VALUE) == HAL_OK);
    RETURN_IF_FALSE(HAL_XSPI_Receive(&hxspi1, value, HAL_XSPI_TIMEOUT_DEFAULT_VALUE) == HAL_OK);

    return true;
}

bool Psram::WriteReg(uint32_t address, const uint8_t value[2])
{
    XSPI_RegularCmdTypeDef cmd = {0};
    cmd.OperationType = HAL_XSPI_OPTYPE_COMMON_CFG;
    cmd.Instruction = CmdWriteReg;
    cmd.InstructionMode = HAL_XSPI_INSTRUCTION_8_LINES;
    cmd.InstructionWidth = HAL_XSPI_INSTRUCTION_8_BITS;
    cmd.InstructionDTRMode = HAL_XSPI_INSTRUCTION_DTR_DISABLE;
    cmd.Address = address;
    cmd.AddressMode = HAL_XSPI_ADDRESS_8_LINES;
    cmd.AddressWidth = HAL_XSPI_ADDRESS_32_BITS;
    cmd.AddressDTRMode = HAL_XSPI_ADDRESS_DTR_ENABLE;
    cmd.AlternateBytesMode = HAL_XSPI_ALT_BYTES_NONE;
    cmd.DataMode = HAL_XSPI_DATA_8_LINES;
    cmd.DataLength = 2;
    cmd.DataDTRMode = HAL_XSPI_DATA_DTR_ENABLE;
    cmd.DummyCycles = 0;
    cmd.DQSMode = HAL_XSPI_DQS_DISABLE;
    RETURN_IF_FALSE(HAL_XSPI_Command(&hxspi1, &cmd, HAL_XSPI_TIMEOUT_DEFAULT_VALUE) == HAL_OK);
    RETURN_IF_FALSE(HAL_XSPI_Transmit(&hxspi1, value, HAL_XSPI_TIMEOUT_DEFAULT_VALUE) == HAL_OK);

    return true;
}

bool Psram::RegConfigure(void)
{
    uint8_t mr0[2] = {0x30, 0x8D};
    uint8_t mr4[2] = {0x20, 0xF0};
    uint8_t mr8[2] = {0x4B, 0x08};
    uint8_t rd[2] = {0};

    const uint32_t latency = 6;

    RETURN_IF_FALSE(WriteReg(Mr0, mr0));
    RETURN_IF_FALSE(ReadReg(Mr0, rd, latency));
    RETURN_IF_FALSE(WriteReg(Mr4, mr4));
    RETURN_IF_FALSE(ReadReg(Mr4, rd, latency));
    RETURN_IF_FALSE(WriteReg(Mr8, mr8));
    RETURN_IF_FALSE(ReadReg(Mr8, rd, latency));

    return true;
}

bool Psram::MemConfigure(void)
{
    XSPI_RegularCmdTypeDef cmd = {0};
    XSPI_MemoryMappedTypeDef mm = {0};

    cmd.OperationType = HAL_XSPI_OPTYPE_WRITE_CFG;
    cmd.Instruction = CmdWrite;
    cmd.InstructionMode = HAL_XSPI_INSTRUCTION_8_LINES;
    cmd.InstructionWidth = HAL_XSPI_INSTRUCTION_8_BITS;
    cmd.InstructionDTRMode = HAL_XSPI_INSTRUCTION_DTR_DISABLE;
    cmd.Address = 0;
    cmd.AddressMode = HAL_XSPI_ADDRESS_8_LINES;
    cmd.AddressWidth = HAL_XSPI_ADDRESS_32_BITS;
    cmd.AddressDTRMode = HAL_XSPI_ADDRESS_DTR_ENABLE;
    cmd.AlternateBytesMode = HAL_XSPI_ALT_BYTES_NONE;
    cmd.DataMode = HAL_XSPI_DATA_16_LINES;
    cmd.DataLength = BufferSize;
    cmd.DataDTRMode = HAL_XSPI_DATA_DTR_ENABLE;
    cmd.DummyCycles = DummyCycles;
    cmd.DQSMode = HAL_XSPI_DQS_ENABLE;
    RETURN_IF_FALSE(HAL_XSPI_Command(&hxspi1, &cmd, HAL_XSPI_TIMEOUT_DEFAULT_VALUE) == HAL_OK);

    cmd.OperationType = HAL_XSPI_OPTYPE_READ_CFG;
    cmd.Instruction = CmdRead;
    RETURN_IF_FALSE(HAL_XSPI_Command(&hxspi1, &cmd, HAL_XSPI_TIMEOUT_DEFAULT_VALUE) == HAL_OK);

    mm.TimeOutActivation = HAL_XSPI_TIMEOUT_COUNTER_ENABLE;
    mm.TimeoutPeriodClock = 0x34;
    RETURN_IF_FALSE(HAL_XSPI_MemoryMapped(&hxspi1, &mm) == HAL_OK);

    return true;
}
