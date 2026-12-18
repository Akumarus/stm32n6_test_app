#pragma once
#include "../macro.hpp"
#include "csi_base.hpp"
#include "dcmipp.h"
#include "stm32n6xx_hal_dcmipp.h"
#include <cstdint>
#include <type_traits>

template <typename T, DCMIPP_HandleTypeDef *Handle, uint32_t Pipe>
class Csi : public CsiBase<Csi<T, Handle, Pipe>> {
    friend class CsiBase<Csi<T, Handle, Pipe>>;
    static_assert(Handle != nullptr, "DCMIPP handle must not be null");

  public:
    constexpr Csi(T &addr) : address(addr) {}

    bool shareEnable() { return HAL_DCMIPP_PIPE_CSI_EnableShare(Handle, DCMIPP_PIPE2) == HAL_OK; }
    bool shareDisable() { return HAL_DCMIPP_PIPE_CSI_DisableShare(Handle, DCMIPP_PIPE2) == HAL_OK; }
    bool disable() { return HAL_DCMIPP_CSI_PIPE_Stop(Handle, Pipe, channel) == HAL_OK; }
    bool enableCapture() { return start<DCMIPP_MODE_SNAPSHOT>(); }
    bool enableStream() { return start<DCMIPP_MODE_CONTINUOUS>(); }

  private:
    template <uint32_t Mode>
    bool start()
    {
        if constexpr (std::is_same_v<T, DCMIPP_FullPlanarDstAddressTypeDef> &&
                      Pipe == DCMIPP_PIPE1) {
            RETURN_IF_FALSE(HAL_DCMIPP_CSI_PIPE_FullPlanarStart(Handle, Pipe, channel, &address,
                                                                Mode) == HAL_OK);
        } else if constexpr (std::is_same_v<T, DCMIPP_SemiPlanarDstAddressTypeDef> &&
                             Pipe == DCMIPP_PIPE1) {
            RETURN_IF_FALSE(HAL_DCMIPP_CSI_PIPE_SemiPlanarStart(Handle, Pipe, channel, &address,
                                                                Mode) == HAL_OK);
        } else {
            RETURN_IF_FALSE(HAL_DCMIPP_CSI_PIPE_Start(Handle, Pipe, channel, address, Mode) ==
                            HAL_OK);
        }
        return true;
    }

    uint32_t channel = 1;
    T &address = {};
};
