#pragma once
#include "../../macro.hpp"
#include "lcd.h"
// #include "stm32n6570_discovery_conf.h"
// #include "stm32n6570_discovery_lcd.h"
#include "stm32n657xx.h"
#include "stm32n6xx_hal_gpio.h"
#include "stm32n6xx_hal_ltdc.h"
#include "stm32n6xx_hal_rcc.h"
#include "stm32n6xx_hal_rcc_ex.h"
#include <cstdint>

class PLtdc {
  public:
    static bool Init(uint32_t width, uint32_t height, uint32_t format, uint32_t address)
    {
        RETURN_IF_FALSE(InitDma2D());
        RETURN_IF_FALSE(InitGpio());
        RETURN_IF_FALSE(InitClock());
        RETURN_IF_FALSE(InitHardware(width, height));
        RETURN_IF_FALSE(ConfigLayer(width, height, format));
        RETURN_IF_FALSE(SetLayerAddress(0, address));
        RETURN_IF_FALSE(Enable());
        return true;
    }

  private:
    static constexpr uint32_t Hsync = 4;
    static constexpr uint32_t Hbp = 4;
    static constexpr uint32_t Hfp = 4;
    static constexpr uint32_t Vsync = 4;
    static constexpr uint32_t Vbp = 4;
    static constexpr uint32_t Vfp = 4;

    static inline LTDC_HandleTypeDef ltdc = {0};
    static inline bool reloadEnable = true;

    static bool InitDma2D(void)
    {
        /** Enable the DMA2D clock */
        __HAL_RCC_DMA2D_CLK_ENABLE();

        /** Toggle Sw reset of DMA2D IP */
        __HAL_RCC_DMA2D_FORCE_RESET();
        __HAL_RCC_DMA2D_RELEASE_RESET();

        return true;
    }

    static bool InitGpio(void)
    {
        __HAL_RCC_LTDC_CLK_ENABLE();

        __HAL_RCC_LTDC_FORCE_RESET();
        __HAL_RCC_LTDC_RELEASE_RESET();

        __HAL_RCC_GPIOA_CLK_ENABLE();
        __HAL_RCC_GPIOB_CLK_ENABLE();
        __HAL_RCC_GPIOD_CLK_ENABLE();
        __HAL_RCC_GPIOE_CLK_ENABLE();
        __HAL_RCC_GPIOG_CLK_ENABLE();
        __HAL_RCC_GPIOH_CLK_ENABLE();
        __HAL_RCC_GPIOQ_CLK_ENABLE();

        GPIO_InitTypeDef config = {0};
        config.Mode = GPIO_MODE_AF_PP;
        config.Pull = GPIO_NOPULL;
        config.Speed = GPIO_SPEED_FREQ_HIGH;

        /* G3, G2, B7, B1, B6, R5 */
        config.Pin = GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_7 | GPIO_PIN_8 | GPIO_PIN_15;
        config.Alternate = GPIO_AF14_LCD;
        HAL_GPIO_Init(GPIOA, &config);

        /* LCD_CLK, LCD_HSYNC B2, R3, G6, G5, G4 */
        config.Pin = GPIO_PIN_13 | GPIO_PIN_14 | GPIO_PIN_2 | GPIO_PIN_4 | GPIO_PIN_11 |
                     GPIO_PIN_12 | GPIO_PIN_15;
        config.Alternate = GPIO_AF14_LCD;
        HAL_GPIO_Init(GPIOB, &config);

        /* R7, R1, R2 */
        config.Pin = GPIO_PIN_8 | GPIO_PIN_9 | GPIO_PIN_15;
        config.Alternate = GPIO_AF14_LCD;
        HAL_GPIO_Init(GPIOD, &config);

        /* LCD_VSYNC */
        config.Pin = GPIO_PIN_11;
        config.Alternate = GPIO_AF14_LCD;
        HAL_GPIO_Init(GPIOE, &config);

        /* R0, G1, B3, G7, R6, G0 */
        config.Pin = GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_6 | GPIO_PIN_8 | GPIO_PIN_11 | GPIO_PIN_12;
        config.Alternate = GPIO_AF14_LCD;
        HAL_GPIO_Init(GPIOG, &config);

        /* B4, R4, B5 */
        config.Pin = GPIO_PIN_3 | GPIO_PIN_4 | GPIO_PIN_6;
        config.Alternate = GPIO_AF14_LCD;
        HAL_GPIO_Init(GPIOH, &config);

        /* NRST */
        config.Pin = GPIO_PIN_1;
        config.Mode = GPIO_MODE_OUTPUT_PP;
        HAL_GPIO_Init(GPIOE, &config);

        /* LCD_ONOFF, LCD_BL_CTRL */
        config.Pin = GPIO_PIN_3 | GPIO_PIN_6;
        config.Mode = GPIO_MODE_OUTPUT_PP;
        HAL_GPIO_Init(GPIOQ, &config);

        /* LCD_DE */
        config.Pin = GPIO_PIN_13;
        config.Mode = GPIO_MODE_OUTPUT_PP;
        HAL_GPIO_Init(GPIOG, &config);

        HAL_GPIO_WritePin(GPIOQ, GPIO_PIN_3, GPIO_PIN_SET); /* LCD On */ /* PQ3  LCD_ONOFF   */
        HAL_GPIO_WritePin(GPIOG, GPIO_PIN_13, GPIO_PIN_SET); /* Display Enable */ /* PG13 LCD_DE */
        HAL_GPIO_WritePin(GPIOQ, GPIO_PIN_6, GPIO_PIN_SET);

        return true;
    }

    static bool InitClock(void)
    {
        RCC_PeriphCLKInitTypeDef rcc = {0};
        rcc.PeriphClockSelection = RCC_PERIPHCLK_LTDC;
        rcc.LtdcClockSelection = RCC_LTDCCLKSOURCE_IC16;
        rcc.ICSelection[RCC_IC16].ClockSelection = RCC_ICCLKSOURCE_PLL4;
        rcc.ICSelection[RCC_IC16].ClockDivider = 48;
        RETURN_IF_FALSE(HAL_RCCEx_PeriphCLKConfig(&rcc) == HAL_OK);

        return true;
    }

    static bool InitHardware(uint32_t width, uint32_t height)
    {
        ltdc.Instance = LTDC;
        ltdc.Init.HSPolarity = LTDC_HSPOLARITY_AL;
        ltdc.Init.VSPolarity = LTDC_VSPOLARITY_AL;
        ltdc.Init.DEPolarity = LTDC_DEPOLARITY_AL;
        ltdc.Init.PCPolarity = LTDC_PCPOLARITY_IPC;
        ltdc.Init.HorizontalSync = Hsync - 1U;
        ltdc.Init.AccumulatedHBP = Hsync + Hbp - 1U;
        ltdc.Init.AccumulatedActiveW = Hsync + width + Hbp - 1U;
        ltdc.Init.TotalWidth = Hsync + width + Hbp + Hfp - 1U;
        ltdc.Init.VerticalSync = Vsync - 1U;
        ltdc.Init.AccumulatedVBP = Vsync + Vbp - 1U;
        ltdc.Init.AccumulatedActiveH = Vsync + height + Vbp - 1U;
        ltdc.Init.TotalHeigh = Vsync + height + Vbp + Vfp - 1U;
        ltdc.Init.Backcolor.Blue = 0;
        ltdc.Init.Backcolor.Green = 0;
        ltdc.Init.Backcolor.Red = 0;
        RETURN_IF_FALSE(HAL_LTDC_Init(&ltdc) == HAL_OK);

        return true;
    }

    static bool ConfigLayer(uint32_t width, uint32_t height, uint32_t format)
    {
        LTDC_LayerCfgTypeDef layer = {0};
        layer.WindowX0 = 0;
        layer.WindowX1 = width;
        layer.WindowY0 = 0;
        layer.WindowY1 = height;
        layer.PixelFormat = format;
        layer.Alpha = LTDC_LxCACR_CONSTA;
        layer.Alpha0 = 0;
        layer.BlendingFactor1 = LTDC_BLENDING_FACTOR1_PAxCA;
        layer.BlendingFactor2 = LTDC_BLENDING_FACTOR2_PAxCA;
        layer.FBStartAdress = 0x91400000U;
        layer.ImageWidth = (width - 0);
        layer.ImageHeight = (height - 0);
        layer.Backcolor.Blue = 0;
        layer.Backcolor.Green = 0;
        layer.Backcolor.Red = 0;
        RETURN_IF_FALSE(HAL_LTDC_ConfigLayer(&ltdc, &layer, 0) == HAL_OK);

        return true;
    }

    static bool SetLayerAddress(uint32_t layerIdx, uint32_t address)
    {
        if (reloadEnable)
            RETURN_IF_FALSE(HAL_LTDC_SetAddress(&ltdc, address, layerIdx) == HAL_OK);
        else
            RETURN_IF_FALSE(HAL_LTDC_SetAddress_NoReload(&ltdc, address, layerIdx) == HAL_OK);

        return true;
    }

    static bool Enable(void)
    {
        __HAL_LTDC_ENABLE(&ltdc);
        HAL_GPIO_WritePin(GPIOG, GPIO_PIN_13, GPIO_PIN_SET);
        return true;
    }
};