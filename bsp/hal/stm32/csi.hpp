#pragma once
#include "../macro.hpp"
#include "csi_base.hpp"
#include "dcmipp.h"
#include "stm32n6xx_hal_dcmipp.h"
#include <cstdint>

template <DCMIPP_HandleTypeDef *Handle>
class Csi : public CsiBase<Csi<Handle>> {
    friend class CsiBase<Csi<Handle>>;
    static_assert(Handle != nullptr, "DCMIPP handle must not be null");

  public:
    bool configBitDepth(uint8_t bits)
    {
        DCMIPP_CSI_PIPE_ConfTypeDef cfg = {};
        cfg.DataTypeMode = DCMIPP_DTMODE_DTIDA;
        cfg.DataTypeIDA = (bits == 12) ? DCMIPP_DT_RAW12 : DCMIPP_DT_RAW10;
        cfg.DataTypeIDB = cfg.DataTypeIDA;

        RETURN_IF_FALSE(HAL_DCMIPP_CSI_PIPE_SetConfig(Handle, DCMIPP_PIPE1, &cfg) == HAL_OK);

        const uint32_t fmt = (bits == 12) ? DCMIPP_CSI_DT_BPP12 : DCMIPP_CSI_DT_BPP10;
        return HAL_DCMIPP_CSI_SetVCConfig(Handle, 0, fmt) == HAL_OK;
    }

    bool configAddress(uint32_t addr)
    {
        singleAddr = addr;
        bufferFormat = BufferFormat::Single;
        return true;
    }

    bool configAddress(const DCMIPP_SemiPlanarDstAddressTypeDef *addr)
    {
        if (addr == nullptr)
            return false;

        semiAddr = *addr;
        bufferFormat = BufferFormat::SemiPlanar;
        return true;
    }

    bool configAddress(const DCMIPP_FullPlanarDstAddressTypeDef *addr)
    {
        if (addr == nullptr)
            return false;

        fullAddr = *addr;
        bufferFormat = BufferFormat::FullPlanar;
        return true;
    }

    static bool enablePipe2(uint32_t addr)
    {
        RETURN_IF_TRUE((addr & 0xF) != 0);
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_CSI_EnableShare(Handle, DCMIPP_PIPE2) == HAL_OK);
        RETURN_IF_FALSE(HAL_DCMIPP_CSI_PIPE_Start(Handle, DCMIPP_PIPE2, DCMIPP_VIRTUAL_CHANNEL1,
                                                  addr, DCMIPP_MODE_CONTINUOUS) == HAL_OK);
        return true;
    }

    static bool disablePipe2()
    {
        RETURN_IF_FALSE(HAL_DCMIPP_CSI_PIPE_Stop(Handle, DCMIPP_PIPE2, DCMIPP_VIRTUAL_CHANNEL1) ==
                        HAL_OK);
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_CSI_DisableShare(Handle, DCMIPP_PIPE2) == HAL_OK);
        return true;
    }

    static void OnFrame() { frameReady = true; }
    static bool IsReady() { return frameReady; }

    static void OnPipe0Frame() { ++pipe0Frame; }
    static void OnPipe1Frame() { ++pipe1Frame; }
    static void OnPipe2Frame() { ++pipe2Frame; }

    static uint32_t TakePipe0Frames() { return Take(pipe0Frame); }
    static uint32_t TakePipe1Frames() { return Take(pipe1Frame); }
    static uint32_t TakePipe2Frames() { return Take(pipe2Frame); }

  private:
    enum class BufferFormat : uint8_t { None = 0, Single, SemiPlanar, FullPlanar };

    template <uint32_t Mode> bool start()
    {
        switch (bufferFormat) {
            case BufferFormat::Single:
                return HAL_DCMIPP_CSI_PIPE_Start(Handle, DCMIPP_PIPE1, DCMIPP_VIRTUAL_CHANNEL0,
                                                 singleAddr, Mode) == HAL_OK;

            case BufferFormat::SemiPlanar:
                return HAL_DCMIPP_CSI_PIPE_SemiPlanarStart(
                           Handle, DCMIPP_PIPE1, DCMIPP_VIRTUAL_CHANNEL0, &semiAddr, Mode) == HAL_OK;

            case BufferFormat::FullPlanar:
                return HAL_DCMIPP_CSI_PIPE_FullPlanarStart(
                           Handle, DCMIPP_PIPE1, DCMIPP_VIRTUAL_CHANNEL0, &fullAddr, Mode) == HAL_OK;

            default: return false;
        }
    }

    bool initImpl()
    {
        MX_DCMIPP_Init();
        __HAL_DCMIPP_CSI_ENABLE_IT(CSI, DCMIPP_CSI_IT_SOF0 | DCMIPP_CSI_IT_EOF0);
        return true;
    }

    bool enableStreamImpl()
    {
        frameReady = false;
        return start<DCMIPP_MODE_CONTINUOUS>();
    }

    bool disableStreamImpl()
    {
        return HAL_DCMIPP_CSI_PIPE_Stop(Handle, DCMIPP_PIPE1, DCMIPP_VIRTUAL_CHANNEL0) == HAL_OK;
    }

    bool enableCaptureImpl()
    {
        frameReady = false;
        return start<DCMIPP_MODE_SNAPSHOT>();
    }

    bool disableCaptureImpl() { return disableStreamImpl(); }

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

    uint32_t singleAddr = 0;
    DCMIPP_SemiPlanarDstAddressTypeDef semiAddr = {};
    DCMIPP_FullPlanarDstAddressTypeDef fullAddr = {};
    BufferFormat bufferFormat = BufferFormat::None;
};

using Csi1 = Csi<&hdcmipp>;
