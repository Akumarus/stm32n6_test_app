#include "display.hpp"
#include "stm32n6xx_hal.h"
#include <cstring>

// extern "C" {
// #include "stm32n6570_discovery_lcd.h"
// }
#include "p_ltdc.hpp"

/* PLL4 в проекте = 1200 МГц. Для RK050HR18 нужен PCLK ~25 МГц. */
extern "C" HAL_StatusTypeDef MX_LTDC_ClockConfig(LTDC_HandleTypeDef *hltdc)
{
    (void)hltdc;

    RCC_PeriphCLKInitTypeDef clk = {};
    clk.PeriphClockSelection = RCC_PERIPHCLK_LTDC;
    clk.LtdcClockSelection = RCC_LTDCCLKSOURCE_IC16;
    clk.ICSelection[RCC_IC16].ClockSelection = RCC_ICCLKSOURCE_PLL4;
    clk.ICSelection[RCC_IC16].ClockDivider = 48;
    return HAL_RCCEx_PeriphCLKConfig(&clk);
}

bool Display::Init()
{
    // if (BSP_LCD_InitEx(0, LCD_ORIENTATION_LANDSCAPE, LCD_PIXEL_FORMAT_RGB565, Width, Height) !=
    //     BSP_ERROR_NONE) {
    //     return false;
    // }

    memset(frameBuffer, 0, Width * Height * BytesPerPixel);
    PLtdc::Init(Width, Height, LTDC_PIXEL_FORMAT_RGB565, uint32_t(uintptr_t(frameBuffer)));
    // BSP_LCD_SetLayerAddress(0, 0, uint32_t(uintptr_t(frameBuffer)));
    // BSP_LCD_SetActiveLayer(0, 0);
    // BSP_LCD_DisplayOn(0);
    return true;
}

uint8_t *Display::FrameBuffer() { return frameBuffer; }
