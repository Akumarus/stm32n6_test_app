#include "xspi.h"
#include <stdint.h>

/* APS256xx (APMemory) PSRAM, XSPI1, 16 lines. */

#define PSRAM_READ_CMD        0x00u
#define PSRAM_WRITE_CMD       0x80u
#define PSRAM_READ_REG_CMD    0x40u
#define PSRAM_WRITE_REG_CMD   0xC0u

#define PSRAM_MR0             0x00000000u
#define PSRAM_MR4             0x00000004u
#define PSRAM_MR8             0x00000008u

#define PSRAM_DUMMY_CYCLES    6u
#define PSRAM_BUFFERSIZE      10240u

XSPI_HandleTypeDef hxspi1;

static int psram_write_reg(uint32_t address, const uint8_t value[2])
{
    XSPI_RegularCmdTypeDef cmd = {0};

    cmd.OperationType      = HAL_XSPI_OPTYPE_COMMON_CFG;
    cmd.InstructionMode    = HAL_XSPI_INSTRUCTION_8_LINES;
    cmd.InstructionWidth   = HAL_XSPI_INSTRUCTION_8_BITS;
    cmd.InstructionDTRMode = HAL_XSPI_INSTRUCTION_DTR_DISABLE;
    cmd.Instruction        = PSRAM_WRITE_REG_CMD;
    cmd.AddressMode        = HAL_XSPI_ADDRESS_8_LINES;
    cmd.AddressWidth       = HAL_XSPI_ADDRESS_32_BITS;
    cmd.AddressDTRMode     = HAL_XSPI_ADDRESS_DTR_ENABLE;
    cmd.Address            = address;
    cmd.AlternateBytesMode = HAL_XSPI_ALT_BYTES_NONE;
    cmd.DataMode           = HAL_XSPI_DATA_8_LINES;
    cmd.DataDTRMode        = HAL_XSPI_DATA_DTR_ENABLE;
    cmd.DataLength         = 2;
    cmd.DummyCycles        = 0;
    cmd.DQSMode            = HAL_XSPI_DQS_DISABLE;

    if (HAL_XSPI_Command(&hxspi1, &cmd, HAL_XSPI_TIMEOUT_DEFAULT_VALUE) != HAL_OK)
        return 0;
    if (HAL_XSPI_Transmit(&hxspi1, (uint8_t *)value, HAL_XSPI_TIMEOUT_DEFAULT_VALUE) != HAL_OK)
        return 0;
    return 1;
}

static int psram_read_reg(uint32_t address, uint8_t value[2], uint32_t latency)
{
    XSPI_RegularCmdTypeDef cmd = {0};

    cmd.OperationType      = HAL_XSPI_OPTYPE_COMMON_CFG;
    cmd.InstructionMode    = HAL_XSPI_INSTRUCTION_8_LINES;
    cmd.InstructionWidth   = HAL_XSPI_INSTRUCTION_8_BITS;
    cmd.InstructionDTRMode = HAL_XSPI_INSTRUCTION_DTR_DISABLE;
    cmd.Instruction        = PSRAM_READ_REG_CMD;
    cmd.AddressMode        = HAL_XSPI_ADDRESS_8_LINES;
    cmd.AddressWidth       = HAL_XSPI_ADDRESS_32_BITS;
    cmd.AddressDTRMode     = HAL_XSPI_ADDRESS_DTR_ENABLE;
    cmd.Address            = address;
    cmd.AlternateBytesMode = HAL_XSPI_ALT_BYTES_NONE;
    cmd.DataMode           = HAL_XSPI_DATA_8_LINES;
    cmd.DataDTRMode        = HAL_XSPI_DATA_DTR_ENABLE;
    cmd.DataLength         = 2;
    cmd.DummyCycles        = latency;
    cmd.DQSMode            = HAL_XSPI_DQS_DISABLE;

    if (HAL_XSPI_Command(&hxspi1, &cmd, HAL_XSPI_TIMEOUT_DEFAULT_VALUE) != HAL_OK)
        return 0;
    if (HAL_XSPI_Receive(&hxspi1, value, HAL_XSPI_TIMEOUT_DEFAULT_VALUE) != HAL_OK)
        return 0;
    return 1;
}

static int psram_configure(void)
{
    uint8_t mr0[2] = {0x30, 0x8D}; /* latency type / drive strength */
    uint8_t mr4[2] = {0x20, 0xF0}; /* write latency 7 up to 200 MHz */
    uint8_t mr8[2] = {0x4B, 0x08}; /* burst type */
    uint8_t rd[2] = {0};
    const uint32_t latency = 6;

    if (!psram_write_reg(PSRAM_MR0, mr0))
        return 0;
    if (!psram_read_reg(PSRAM_MR0, rd, latency))
        return 0;

    if (!psram_write_reg(PSRAM_MR4, mr4))
        return 0;
    if (!psram_read_reg(PSRAM_MR4, rd, latency))
        return 0;

    if (!psram_write_reg(PSRAM_MR8, mr8))
        return 0;
    if (!psram_read_reg(PSRAM_MR8, rd, 6))
        return 0;

    return 1;
}

static int psram_enable_memory_mapped(void)
{
    XSPI_RegularCmdTypeDef cmd = {0};
    XSPI_MemoryMappedTypeDef mm = {0};

    cmd.OperationType      = HAL_XSPI_OPTYPE_WRITE_CFG;
    cmd.InstructionMode    = HAL_XSPI_INSTRUCTION_8_LINES;
    cmd.InstructionWidth   = HAL_XSPI_INSTRUCTION_8_BITS;
    cmd.InstructionDTRMode = HAL_XSPI_INSTRUCTION_DTR_DISABLE;
    cmd.Instruction        = PSRAM_WRITE_CMD;
    cmd.AddressMode        = HAL_XSPI_ADDRESS_8_LINES;
    cmd.AddressWidth       = HAL_XSPI_ADDRESS_32_BITS;
    cmd.AddressDTRMode     = HAL_XSPI_ADDRESS_DTR_ENABLE;
    cmd.Address            = 0;
    cmd.AlternateBytesMode = HAL_XSPI_ALT_BYTES_NONE;
    cmd.DataMode           = HAL_XSPI_DATA_16_LINES;
    cmd.DataDTRMode        = HAL_XSPI_DATA_DTR_ENABLE;
    cmd.DataLength         = PSRAM_BUFFERSIZE;
    cmd.DummyCycles        = PSRAM_DUMMY_CYCLES;
    cmd.DQSMode            = HAL_XSPI_DQS_ENABLE;

    if (HAL_XSPI_Command(&hxspi1, &cmd, HAL_XSPI_TIMEOUT_DEFAULT_VALUE) != HAL_OK)
        return 0;

    cmd.OperationType = HAL_XSPI_OPTYPE_READ_CFG;
    cmd.Instruction   = PSRAM_READ_CMD;
    cmd.DummyCycles   = PSRAM_DUMMY_CYCLES;

    if (HAL_XSPI_Command(&hxspi1, &cmd, HAL_XSPI_TIMEOUT_DEFAULT_VALUE) != HAL_OK)
        return 0;

    mm.TimeOutActivation  = HAL_XSPI_TIMEOUT_COUNTER_ENABLE;
    mm.TimeoutPeriodClock = 0x34;

    if (HAL_XSPI_MemoryMapped(&hxspi1, &mm) != HAL_OK)
        return 0;
    return 1;
}

static int psram_init_hw(void)
{
    XSPIM_CfgTypeDef xspim = {0};

    hxspi1.Instance = XSPI1;
    hxspi1.Init.FifoThresholdByte = 4;
    hxspi1.Init.MemoryMode = HAL_XSPI_SINGLE_MEM;
    hxspi1.Init.MemoryType = HAL_XSPI_MEMTYPE_APMEM_16BITS;
    hxspi1.Init.MemorySize = HAL_XSPI_SIZE_256MB;
    hxspi1.Init.ChipSelectHighTimeCycle = 5;
    hxspi1.Init.FreeRunningClock = HAL_XSPI_FREERUNCLK_DISABLE;
    hxspi1.Init.ClockMode = HAL_XSPI_CLOCK_MODE_0;
    hxspi1.Init.WrapSize = HAL_XSPI_WRAP_NOT_SUPPORTED;
    hxspi1.Init.ClockPrescaler = 1; /* сначала 100 МГц для настройки */
    hxspi1.Init.SampleShifting = HAL_XSPI_SAMPLE_SHIFT_NONE;
    hxspi1.Init.DelayHoldQuarterCycle = HAL_XSPI_DHQC_DISABLE;
    hxspi1.Init.ChipSelectBoundary = HAL_XSPI_BONDARYOF_4KB;
    hxspi1.Init.MaxTran = 0;
    hxspi1.Init.Refresh = 0;
    hxspi1.Init.MemorySelect = HAL_XSPI_CSSEL_NCS1;

    if (HAL_XSPI_Init(&hxspi1) != HAL_OK)
        return 0;

    xspim.nCSOverride = HAL_XSPI_CSSEL_OVR_NCS1;
    xspim.IOPort = HAL_XSPIM_IOPORT_1;
    xspim.Req2AckTime = 1;
    if (HAL_XSPIM_Config(&hxspi1, &xspim, HAL_XSPI_TIMEOUT_DEFAULT_VALUE) != HAL_OK)
        return 0;
    return 1;
}

int PSRAM_Init(void)
{
    if (!psram_init_hw())
        return 0;
    if (!psram_configure())
        return 0;

    /* 200 МГц: HCLK = 200 МГц, prescaler 0 */
    HAL_XSPI_SetClockPrescaler(&hxspi1, 0);

    if (!psram_enable_memory_mapped())
        return 0;
    return 1;
}

void HAL_XSPI_MspInit(XSPI_HandleTypeDef *hxspi)
{
    if (hxspi->Instance != XSPI1)
        return;

    __HAL_RCC_PWR_CLK_ENABLE();
    HAL_PWREx_EnableVddIO2();
    HAL_PWREx_ConfigVddIORange(PWR_VDDIO2, PWR_VDDIO_RANGE_1V8);

    RCC_PeriphCLKInitTypeDef clk = {0};
    clk.PeriphClockSelection = RCC_PERIPHCLK_XSPI1;
    clk.Xspi1ClockSelection = RCC_XSPI1CLKSOURCE_HCLK;
    (void)HAL_RCCEx_PeriphCLKConfig(&clk);

    __HAL_RCC_XSPIM_CLK_ENABLE();
    __HAL_RCC_XSPI1_CLK_ENABLE();
    __HAL_RCC_GPIOP_CLK_ENABLE();
    __HAL_RCC_GPIOO_CLK_ENABLE();

    GPIO_InitTypeDef gpio = {0};
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    gpio.Alternate = GPIO_AF9_XSPIM_P1;

    /* PP7..PP0, PP15..PP8 -> XSPIM_P1_IO7..IO0, IO15..IO8 */
    gpio.Pin = GPIO_PIN_7 | GPIO_PIN_6 | GPIO_PIN_0 | GPIO_PIN_4 |
               GPIO_PIN_1 | GPIO_PIN_15 | GPIO_PIN_5 | GPIO_PIN_12 |
               GPIO_PIN_3 | GPIO_PIN_2 | GPIO_PIN_13 | GPIO_PIN_11 |
               GPIO_PIN_8 | GPIO_PIN_14 | GPIO_PIN_9 | GPIO_PIN_10;
    HAL_GPIO_Init(GPIOP, &gpio);

    /* PO2/PO3 -> DQS0/DQS1, PO0 -> NCS1, PO4 -> CLK */
    gpio.Pin = GPIO_PIN_2 | GPIO_PIN_3 | GPIO_PIN_0 | GPIO_PIN_4;
    HAL_GPIO_Init(GPIOO, &gpio);
}

void HAL_XSPI_MspDeInit(XSPI_HandleTypeDef *hxspi)
{
    if (hxspi->Instance != XSPI1)
        return;

    __HAL_RCC_XSPIM_CLK_DISABLE();
    __HAL_RCC_XSPI1_CLK_DISABLE();

    HAL_GPIO_DeInit(GPIOP, GPIO_PIN_7 | GPIO_PIN_6 | GPIO_PIN_0 | GPIO_PIN_4 |
                            GPIO_PIN_1 | GPIO_PIN_15 | GPIO_PIN_5 | GPIO_PIN_12 |
                            GPIO_PIN_3 | GPIO_PIN_2 | GPIO_PIN_13 | GPIO_PIN_11 |
                            GPIO_PIN_8 | GPIO_PIN_14 | GPIO_PIN_9 | GPIO_PIN_10);
    HAL_GPIO_DeInit(GPIOO, GPIO_PIN_2 | GPIO_PIN_3 | GPIO_PIN_0 | GPIO_PIN_4);
}
