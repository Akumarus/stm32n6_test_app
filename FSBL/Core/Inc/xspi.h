#pragma once

#include "stm32n6xx_hal.h"

#ifdef __cplusplus
extern "C" {
#endif

extern XSPI_HandleTypeDef hxspi1;

/* Инициализация APS256 PSRAM на XSPI1 и переход в memory-mapped режим.
   Возвращает 1 при успехе. */
int PSRAM_Init(void);

#ifdef __cplusplus
}
#endif
