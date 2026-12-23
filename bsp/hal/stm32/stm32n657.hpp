#pragma once

/* Платформенный слой STM32N657: инклуды устройства и именованные пины. */
#include "gpio.hpp"
#include "stm32n657xx.h"
#include "stm32n6xx_hal.h"

using GpioA00 = Gpio<GPIOA_BASE, GPIO_PIN_0>;   /* LCD G3 */
using GpioA01 = Gpio<GPIOA_BASE, GPIO_PIN_1>;   /* LCD G2 */
using GpioA02 = Gpio<GPIOA_BASE, GPIO_PIN_2>;   /* LCD B7 */
using GpioA07 = Gpio<GPIOA_BASE, GPIO_PIN_7>;   /* LCD B1 */
using GpioA08 = Gpio<GPIOA_BASE, GPIO_PIN_8>;   /* LCD B6 */
using GpioA15 = Gpio<GPIOA_BASE, GPIO_PIN_15>; /* LCD R5 */

using GpioB02 = Gpio<GPIOB_BASE, GPIO_PIN_2>;   /* LCD B2 */
using GpioB04 = Gpio<GPIOB_BASE, GPIO_PIN_4>;   /* LCD R3 */
using GpioB11 = Gpio<GPIOB_BASE, GPIO_PIN_11>; /* LCD G6 */
using GpioB12 = Gpio<GPIOB_BASE, GPIO_PIN_12>; /* LCD G5 */
using GpioB13 = Gpio<GPIOB_BASE, GPIO_PIN_13>; /* LCD_CLK */
using GpioB14 = Gpio<GPIOB_BASE, GPIO_PIN_14>; /* LCD_HSYNC */
using GpioB15 = Gpio<GPIOB_BASE, GPIO_PIN_15>; /* LCD G4 */

using GpioC01 = Gpio<GPIOC_BASE, GPIO_PIN_1>; /* I2C1_SDA (SCCB сенсора) */
using GpioC08 = Gpio<GPIOC_BASE, GPIO_PIN_8>; /* PON модуля камеры (через обратный шлейф) */

using GpioD04 = Gpio<GPIOD_BASE, GPIO_PIN_4>;   /* I2C2_SDA (GT911) */
using GpioD08 = Gpio<GPIOD_BASE, GPIO_PIN_8>;   /* LCD R7 */
using GpioD09 = Gpio<GPIOD_BASE, GPIO_PIN_9>;   /* LCD R1 */
using GpioD14 = Gpio<GPIOD_BASE, GPIO_PIN_14>;  /* I2C2_SCL (GT911) */
using GpioD15 = Gpio<GPIOD_BASE, GPIO_PIN_15>;  /* LCD R2 */

using GpioE01 = Gpio<GPIOE_BASE, GPIO_PIN_1>;   /* LCD NRST */
using GpioE11 = Gpio<GPIOE_BASE, GPIO_PIN_11>; /* LCD_VSYNC */

using GpioG00 = Gpio<GPIOG_BASE, GPIO_PIN_0>;   /* LCD R0 */
using GpioG01 = Gpio<GPIOG_BASE, GPIO_PIN_1>;   /* LCD G1 */
using GpioG06 = Gpio<GPIOG_BASE, GPIO_PIN_6>;   /* LCD B3 */
using GpioG08 = Gpio<GPIOG_BASE, GPIO_PIN_8>;   /* LCD G7 */
using GpioG11 = Gpio<GPIOG_BASE, GPIO_PIN_11>; /* LCD R6 */
using GpioG12 = Gpio<GPIOG_BASE, GPIO_PIN_12>; /* LCD G0 */
using GpioG13 = Gpio<GPIOG_BASE, GPIO_PIN_13>; /* LCD_DE */

using GpioH03 = Gpio<GPIOH_BASE, GPIO_PIN_3>; /* LCD B4 */
using GpioH04 = Gpio<GPIOH_BASE, GPIO_PIN_4>; /* LCD R4 */
using GpioH06 = Gpio<GPIOH_BASE, GPIO_PIN_6>; /* LCD B5 */
using GpioH09 = Gpio<GPIOH_BASE, GPIO_PIN_9>; /* I2C1_SCL (SCCB сенсора) */

using GpioQ03 = Gpio<GPIOQ_BASE, GPIO_PIN_3>; /* LCD_ONOFF */
using GpioQ04 = Gpio<GPIOQ_BASE, GPIO_PIN_4>; /* GT911 INT */
using GpioQ06 = Gpio<GPIOQ_BASE, GPIO_PIN_6>; /* LCD_BL_CTRL */
