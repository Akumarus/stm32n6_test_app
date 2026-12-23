#pragma once
#include "../ctitical.hpp"
#include "../macro.hpp"
#include "dcmipp.h"
#include "stm32n6xx_hal_dcmipp.h"
#include <cstdint>

template <DCMIPP_HandleTypeDef *Handle>
class Csi {
    static_assert(Handle != nullptr, "DCMIPP handle must not be null");

  public:
    bool init()
    {
        MX_DCMIPP_Init();
        __HAL_DCMIPP_CSI_ENABLE_IT(CSI, DCMIPP_CSI_IT_SOF0 | DCMIPP_CSI_IT_EOF0);
        return true;
    }

    /* Задаёт требуемую скорость D-PHY в Мбит/с на линию. Применяется
       один раз перед конфигурацией пайплайна. */
    void setPhyBitrate(uint32_t bitrateMbps) { phyBitrateTarget_ = toHalBitrate(bitrateMbps); }

    bool applyPhyBitrate()
    {
        if (phyBitrateTarget_ == 0 || phyBitrateTarget_ == phyBitrateApplied_)
            return true;

        DCMIPP_CSI_ConfTypeDef config = {};
        config.PHYBitrate = phyBitrateTarget_;
        config.DataLaneMapping = DCMIPP_CSI_PHYSICAL_DATA_LANES;
        config.NumberOfLanes = DCMIPP_CSI_TWO_DATA_LANES;
        RETURN_IF_FALSE(HAL_DCMIPP_CSI_SetConfig(Handle, &config) == HAL_OK);
        phyBitrateApplied_ = phyBitrateTarget_;
        return true;
    }

    /* Переключает RAW10/RAW12 для CSI и виртуального канала 0. Вызывать
       до старта пайплайна (при остановленном захвате). */
    bool setBits(uint8_t bits)
    {
        const uint32_t dataType = bits == 12 ? DCMIPP_DT_RAW12 : DCMIPP_DT_RAW10;
        const uint32_t vcFormat = bits == 12 ? DCMIPP_CSI_DT_BPP12 : DCMIPP_CSI_DT_BPP10;

        DCMIPP_CSI_PIPE_ConfTypeDef pipeConfig = {};
        pipeConfig.DataTypeMode = DCMIPP_DTMODE_DTIDA;
        pipeConfig.DataTypeIDA = dataType;
        pipeConfig.DataTypeIDB = dataType;

        RETURN_IF_FALSE(HAL_DCMIPP_CSI_PIPE_SetConfig(Handle, DCMIPP_PIPE0, &pipeConfig) ==
                        HAL_OK);
        RETURN_IF_FALSE(HAL_DCMIPP_CSI_PIPE_SetConfig(Handle, DCMIPP_PIPE1, &pipeConfig) ==
                        HAL_OK);
        RETURN_IF_FALSE(HAL_DCMIPP_CSI_SetVCConfig(Handle, DCMIPP_VIRTUAL_CHANNEL0, vcFormat) ==
                        HAL_OK);
        return true;
    }

    bool start(uint32_t pipe, uint32_t channel, uint32_t addr, uint32_t mode)
    {
        RETURN_IF_TRUE((addr & 0xF) != 0);
        return HAL_DCMIPP_CSI_PIPE_Start(Handle, pipe, channel, addr, mode) == HAL_OK;
    }

    bool start(uint32_t pipe, uint32_t channel, DCMIPP_SemiPlanarDstAddressTypeDef *addr,
               uint32_t mode)
    {
        RETURN_IF_NULL(addr);
        RETURN_IF_TRUE(pipe != DCMIPP_PIPE1);
        return HAL_DCMIPP_CSI_PIPE_SemiPlanarStart(Handle, pipe, channel, addr, mode) == HAL_OK;
    }

    bool start(uint32_t pipe, uint32_t channel, DCMIPP_FullPlanarDstAddressTypeDef *addr,
               uint32_t mode)
    {
        RETURN_IF_NULL(addr);
        RETURN_IF_TRUE(pipe != DCMIPP_PIPE1);
        return HAL_DCMIPP_CSI_PIPE_FullPlanarStart(Handle, pipe, channel, addr, mode) == HAL_OK;
    }

    bool stop(uint32_t pipe, uint32_t channel)
    {
        return HAL_DCMIPP_CSI_PIPE_Stop(Handle, pipe, channel) == HAL_OK;
    }

    bool enableShare() { return HAL_DCMIPP_PIPE_CSI_EnableShare(Handle, DCMIPP_PIPE2) == HAL_OK; }
    bool disableShare() { return HAL_DCMIPP_PIPE_CSI_DisableShare(Handle, DCMIPP_PIPE2) == HAL_OK; }

    static void OnFrame() { frameReady = true; }
    static void clearReady() { frameReady = false; }
    static bool IsReady() { return frameReady; }

    static void OnPipe0Frame() { pipe0Frame = pipe0Frame + 1u; }
    static void OnPipe1Frame() { pipe1Frame = pipe1Frame + 1u; }
    static void OnPipe2Frame() { pipe2Frame = pipe2Frame + 1u; }

    static uint32_t TakePipe0Frames() { return Take(pipe0Frame); }
    static uint32_t TakePipe1Frames() { return Take(pipe1Frame); }
    static uint32_t TakePipe2Frames() { return Take(pipe2Frame); }

  private:
    static uint32_t toHalBitrate(uint32_t mbps)
    {
        if (mbps <= 600u)
            return DCMIPP_CSI_PHY_BT_600;
        if (mbps <= 720u)
            return DCMIPP_CSI_PHY_BT_700;
        return DCMIPP_CSI_PHY_BT_1600;
    }

    static uint32_t Take(volatile uint32_t &counter)
    {
        Critical critical;
        uint32_t value = counter;
        counter = 0;
        return value;
    }

    static inline bool frameReady = false;
    static inline volatile uint32_t pipe0Frame = 0;
    static inline volatile uint32_t pipe1Frame = 0;
    static inline volatile uint32_t pipe2Frame = 0;
    static inline uint32_t phyBitrateTarget_ = 0;
    static inline uint32_t phyBitrateApplied_ = DCMIPP_CSI_PHY_BT_1600;
};

using Csi1 = Csi<&hdcmipp>;
