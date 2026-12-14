#pragma once
#include "csi_base.hpp"
#include "dcmipp.h"
#include "stm32n6xx_hal_dcmipp.h"
#include <cstdint>

class Csi : public CsiBase<Csi> {
    friend class CsiBase<Csi>;

  public:
    constexpr Csi(DCMIPP_TypeDef *dcmipp) : dcmipp(dcmipp) {}

    static bool Init();
    bool configBitDepth(uint8_t bits);

    bool configAddress(uint32_t addr);
    bool configAddress(const DCMIPP_SemiPlanarDstAddressTypeDef *addr);
    bool configAddress(const DCMIPP_FullPlanarDstAddressTypeDef *addr);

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

    template <uint32_t Mode>
    bool start();

    bool enableStreamImpl();
    bool disableStreamImpl();
    bool enableCaptureImpl();
    bool disableCaptureImpl();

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

    DCMIPP_TypeDef *dcmipp;
    uint32_t singleAddr = 0;
    DCMIPP_SemiPlanarDstAddressTypeDef semiAddr = {};
    DCMIPP_FullPlanarDstAddressTypeDef fullAddr = {};
    BufferFormat bufferFormat = BufferFormat::None;
};
