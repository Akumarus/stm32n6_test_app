#pragma once
#include "../../macro.hpp"
#include "stm32n657.hpp"
#include <cstdint>

/* Прямая настройка LTDC без BSP. Слой 0 — видео, слой 1 — OSD. */
class PLtdc {
  public:
    struct Layer
    {
        uint32_t index;
        uint32_t x;
        uint32_t y;
        uint32_t width;
        uint32_t height;
        uint32_t format;
        void *buffer;
    };

    static bool Init(uint32_t backgroundFormat, uint32_t foregroundFormat, uint32_t maxWidth,
                     uint32_t maxHeight)
    {
        (void)backgroundFormat;
        (void)foregroundFormat;

        RETURN_IF_FALSE(InitDma2D());
        RETURN_IF_FALSE(InitGpio());
        RETURN_IF_FALSE(InitClock());
        RETURN_IF_FALSE(InitHardware(maxWidth, maxHeight));
        RETURN_IF_FALSE(Enable());

        return true;
    }

    static bool InitForeground(const Layer &layer)
    {
        RETURN_IF_FALSE(ConfigLayer(layer, LTDC_BLENDING_ORDER_FOREGROUND));
        return true;
    }

    static bool InitBackground(const Layer &layer)
    {
        RETURN_IF_FALSE(ConfigLayer(layer, LTDC_BLENDING_ORDER_BACKGROUND));
        return true;
    }

    /* Меняет адрес кадра слоя. reload=false — применить позже через ReloadLayer(). */
    static bool SetLayerAddress(uint32_t layerIdx, void *buffer, bool reload)
    {
        const uint32_t address = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(buffer));
        if (reload)
            RETURN_IF_FALSE(HAL_LTDC_SetAddress(&ltdc, address, layerIdx) == HAL_OK);
        else
            RETURN_IF_FALSE(HAL_LTDC_SetAddress_NoReload(&ltdc, address, layerIdx) == HAL_OK);
        return true;
    }

    /* Применяет конфигурацию конкретного слоя по вертикальному гашению. */
    static bool ReloadLayer(uint32_t layerIdx)
    {
        return HAL_LTDC_ReloadLayer(&ltdc, LTDC_RELOAD_VERTICAL_BLANKING, layerIdx) == HAL_OK;
    }

  private:
    static constexpr uint32_t Hsync = 4;
    static constexpr uint32_t Hbp = 4;
    static constexpr uint32_t Hfp = 4;
    static constexpr uint32_t Vsync = 4;
    static constexpr uint32_t Vbp = 4;
    static constexpr uint32_t Vfp = 4;

    static inline LTDC_HandleTypeDef ltdc = {0};

    static bool InitDma2D(void)
    {
        __HAL_RCC_DMA2D_CLK_ENABLE();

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

        /* GPIOA: G3, G2, B7, B1, B6, R5 */
        GpioA00::Init(GpioMode::AlternatePushPull, GpioPull::None, GpioSpeed::High, GPIO_AF14_LCD);
        GpioA01::Init(GpioMode::AlternatePushPull, GpioPull::None, GpioSpeed::High, GPIO_AF14_LCD);
        GpioA02::Init(GpioMode::AlternatePushPull, GpioPull::None, GpioSpeed::High, GPIO_AF14_LCD);
        GpioA07::Init(GpioMode::AlternatePushPull, GpioPull::None, GpioSpeed::High, GPIO_AF14_LCD);
        GpioA08::Init(GpioMode::AlternatePushPull, GpioPull::None, GpioSpeed::High, GPIO_AF14_LCD);
        GpioA15::Init(GpioMode::AlternatePushPull, GpioPull::None, GpioSpeed::High, GPIO_AF14_LCD);

        /* GPIOB: B2, R3, G6, G5, LCD_CLK, LCD_HSYNC, G4 */
        GpioB02::Init(GpioMode::AlternatePushPull, GpioPull::None, GpioSpeed::High, GPIO_AF14_LCD);
        GpioB04::Init(GpioMode::AlternatePushPull, GpioPull::None, GpioSpeed::High, GPIO_AF14_LCD);
        GpioB11::Init(GpioMode::AlternatePushPull, GpioPull::None, GpioSpeed::High, GPIO_AF14_LCD);
        GpioB12::Init(GpioMode::AlternatePushPull, GpioPull::None, GpioSpeed::High, GPIO_AF14_LCD);
        GpioB13::Init(GpioMode::AlternatePushPull, GpioPull::None, GpioSpeed::High, GPIO_AF14_LCD);
        GpioB14::Init(GpioMode::AlternatePushPull, GpioPull::None, GpioSpeed::High, GPIO_AF14_LCD);
        GpioB15::Init(GpioMode::AlternatePushPull, GpioPull::None, GpioSpeed::High, GPIO_AF14_LCD);

        /* GPIOD: R7, R1, R2 */
        GpioD08::Init(GpioMode::AlternatePushPull, GpioPull::None, GpioSpeed::High, GPIO_AF14_LCD);
        GpioD09::Init(GpioMode::AlternatePushPull, GpioPull::None, GpioSpeed::High, GPIO_AF14_LCD);
        GpioD15::Init(GpioMode::AlternatePushPull, GpioPull::None, GpioSpeed::High, GPIO_AF14_LCD);

        /* GPIOE: LCD_VSYNC */
        GpioE11::Init(GpioMode::AlternatePushPull, GpioPull::None, GpioSpeed::High, GPIO_AF14_LCD);

        /* GPIOG: R0, G1, B3, G7, R6, G0 */
        GpioG00::Init(GpioMode::AlternatePushPull, GpioPull::None, GpioSpeed::High, GPIO_AF14_LCD);
        GpioG01::Init(GpioMode::AlternatePushPull, GpioPull::None, GpioSpeed::High, GPIO_AF14_LCD);
        GpioG06::Init(GpioMode::AlternatePushPull, GpioPull::None, GpioSpeed::High, GPIO_AF14_LCD);
        GpioG08::Init(GpioMode::AlternatePushPull, GpioPull::None, GpioSpeed::High, GPIO_AF14_LCD);
        GpioG11::Init(GpioMode::AlternatePushPull, GpioPull::None, GpioSpeed::High, GPIO_AF14_LCD);
        GpioG12::Init(GpioMode::AlternatePushPull, GpioPull::None, GpioSpeed::High, GPIO_AF14_LCD);

        /* GPIOH: B4, R4, B5 */
        GpioH03::Init(GpioMode::AlternatePushPull, GpioPull::None, GpioSpeed::High, GPIO_AF14_LCD);
        GpioH04::Init(GpioMode::AlternatePushPull, GpioPull::None, GpioSpeed::High, GPIO_AF14_LCD);
        GpioH06::Init(GpioMode::AlternatePushPull, GpioPull::None, GpioSpeed::High, GPIO_AF14_LCD);

        /* Управляющие линии: PE1 — сброс, PG13 — DE, PQ3 — питание, PQ6 — подсветка. */
        GpioE01::Init(GpioMode::OutputPushPull, GpioPull::None, GpioSpeed::High);
        GpioG13::Init(GpioMode::OutputPushPull, GpioPull::None, GpioSpeed::High);
        GpioQ03::Init(GpioMode::OutputPushPull, GpioPull::None, GpioSpeed::High);
        GpioQ06::Init(GpioMode::OutputPushPull, GpioPull::None, GpioSpeed::High);

        GpioE01::Write(GpioLvl::High);
        GpioQ03::Write(GpioLvl::High);
        GpioG13::Write(GpioLvl::High);
        GpioQ06::Write(GpioLvl::High);

        return true;
    }

    static bool InitClock(void)
    {
        RCC_PeriphCLKInitTypeDef rcc = {0};
        rcc.PeriphClockSelection = RCC_PERIPHCLK_LTDC;
        rcc.LtdcClockSelection = RCC_LTDCCLKSOURCE_IC16;
        rcc.ICSelection[RCC_IC16].ClockSelection = RCC_ICCLKSOURCE_PLL4;
        /* PLL4 = 1200 МГц, 1200 / 48 = 25 МГц PCLK для RK050HR18. */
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

    static bool ConfigLayer(const Layer &layer, uint32_t order)
    {
        LTDC_LayerCfgTypeDef cfg = {0};
        cfg.WindowX0 = layer.x;
        cfg.WindowX1 = layer.x + layer.width;
        cfg.WindowY0 = layer.y;
        cfg.WindowY1 = layer.y + layer.height;
        cfg.PixelFormat = layer.format;
        cfg.Alpha = 0xFF;
        cfg.Alpha0 = 0;
        cfg.BlendingFactor1 = LTDC_BLENDING_FACTOR1_PAxCA;
        cfg.BlendingFactor2 = LTDC_BLENDING_FACTOR2_PAxCA;
        cfg.FBStartAdress = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(layer.buffer));
        cfg.ImageWidth = layer.width;
        cfg.ImageHeight = layer.height;
        cfg.Backcolor.Blue = 0;
        cfg.Backcolor.Green = 0;
        cfg.Backcolor.Red = 0;

        RETURN_IF_FALSE(HAL_LTDC_ConfigLayer(&ltdc, &cfg, layer.index) == HAL_OK);
        RETURN_IF_FALSE(HAL_LTDC_ConfigBlendingOrder(&ltdc, order, layer.index) == HAL_OK);
        return true;
    }

    static bool Enable(void)
    {
        __HAL_LTDC_ENABLE(&ltdc);
        GpioG13::Write(GpioLvl::High);
        return true;
    }
};
