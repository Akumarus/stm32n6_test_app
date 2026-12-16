#pragma once
#include "../../macro.hpp"
#include "caps.hpp"
#include "dcmipp.h"
#include "stm32n6xx_hal_dcmipp.h"

template <DCMIPP_HandleTypeDef *Handle, uint32_t Pipe>
class Stats {
    static_assert(Handle != nullptr, "DCMIPP handle must not be null");
    static_assert(Stm32PipeCaps<Pipe>::stats,
                  "Statistics extraction is available only on DCMIPP pipe 1");

  public:
    static constexpr uint8_t ChannelCount = 3;

    static bool configureChannel(uint8_t channel, uint32_t source,
                                 uint32_t mode = DCMIPP_STAT_EXT_MODE_AVERAGE,
                                 uint32_t bins = DCMIPP_STAT_EXT_AVER_MODE_ALL_PIXELS)
    {
        RETURN_IF_FALSE(channel < ChannelCount);

        DCMIPP_StatisticExtractionConfTypeDef stat = {};
        stat.Mode = mode;
        stat.Source = source;
        stat.Bins = bins;

        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_SetISPStatisticExtractionConfig(Handle, Pipe, channel + 1,
                                                                        &stat) == HAL_OK);
        return true;
    }

    static bool enableChannel(uint8_t channel)
    {
        RETURN_IF_FALSE(channel < ChannelCount);
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_EnableISPStatisticExtraction(Handle, Pipe, channel + 1) ==
                        HAL_OK);
        return true;
    }

    static bool disableChannel(uint8_t channel)
    {
        RETURN_IF_FALSE(channel < ChannelCount);
        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_DisableISPStatisticExtraction(Handle, Pipe, channel + 1) ==
                        HAL_OK);
        return true;
    }

    static bool configureArea(uint32_t hStart, uint32_t vStart, uint32_t hSize, uint32_t vSize)
    {
        RETURN_IF_ZERO(hSize);
        RETURN_IF_ZERO(vSize);

        DCMIPP_StatisticExtractionAreaConfTypeDef area = {};
        area.HStart = hStart;
        area.VStart = vStart;
        area.HSize = hSize;
        area.VSize = vSize;

        RETURN_IF_FALSE(HAL_DCMIPP_PIPE_SetISPAreaStatisticExtractionConfig(Handle, Pipe, &area) ==
                        HAL_OK);
        return true;
    }

    static bool enableArea()
    {
        return HAL_DCMIPP_PIPE_EnableISPAreaStatisticExtraction(Handle, Pipe) == HAL_OK;
    }

    static bool disableArea()
    {
        return HAL_DCMIPP_PIPE_DisableISPAreaStatisticExtraction(Handle, Pipe) == HAL_OK;
    }

    static bool disableAll()
    {
        bool ok = disableArea();
        for (uint8_t i = 0; i < ChannelCount; ++i)
            ok = disableChannel(i) && ok;
        return ok;
    }

    static bool waitFrames(uint32_t frames = 3, uint32_t timeoutMs = 500)
    {
        RETURN_IF_ZERO(frames);

        MODIFY_REG(Handle->Instance->CMCR, DCMIPP_CMCR_PSFC, Pipe << DCMIPP_CMCR_PSFC_Pos);
        const uint32_t frameStart = Handle->Instance->CMFRCR & DCMIPP_CMFRCR_FRMCNT;

        for (uint32_t elapsed = 0; elapsed < timeoutMs; elapsed += 5) {
            HAL_Delay(5);
            if ((Handle->Instance->CMFRCR - frameStart) >= frames)
                return true;
        }
        return false;
    }

    static bool read(uint8_t channel, uint32_t *counter)
    {
        RETURN_IF_NULL(counter);
        RETURN_IF_FALSE(channel < ChannelCount);

        return HAL_DCMIPP_PIPE_GetISPAccumulatedStatisticsCounter(Handle, Pipe, channel + 1,
                                                                  counter) == HAL_OK;
    }

    static bool readAll(uint32_t *counters)
    {
        RETURN_IF_NULL(counters);
        for (uint8_t i = 0; i < ChannelCount; ++i) {
            RETURN_IF_FALSE(read(i, &counters[i]));
        }
        return true;
    }
};
