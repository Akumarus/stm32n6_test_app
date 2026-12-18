#pragma once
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
    static uint32_t Take(volatile uint32_t &counter)
    {
        const uint32_t primask = __get_PRIMASK();
        __disable_irq();
        const uint32_t value = counter;
        counter = 0;
        __set_PRIMASK(primask);
        return value;
    }

    static inline bool frameReady = false;
    static inline volatile uint32_t pipe0Frame = 0;
    static inline volatile uint32_t pipe1Frame = 0;
    static inline volatile uint32_t pipe2Frame = 0;
};

using Csi1 = Csi<&hdcmipp>;
