#pragma once
#include "../../../../macro.hpp"
#include "../../../core/isp_base.hpp"
#include "../stats.hpp"
#include "dcmipp.h"

template <class Isp>
class BlcCalibration {
  public:
    static bool calibrate(Isp &isp, uint32_t width, uint32_t height, uint8_t bits, uint8_t *red,
                          uint8_t *green, uint8_t *blue)
    {
        RETURN_IF_NULL(red);
        RETURN_IF_NULL(green);
        RETURN_IF_NULL(blue);
        RETURN_IF_ZERO(width);
        RETURN_IF_ZERO(height);

        (void)bits;

        using StatsBlock = Stats<Isp::handle, Isp::pipeId>;

        const uint32_t sources[StatsBlock::ChannelCount] = {
            DCMIPP_STAT_EXT_SOURCE_PRE_BLKLVL_R,
            DCMIPP_STAT_EXT_SOURCE_PRE_BLKLVL_G,
            DCMIPP_STAT_EXT_SOURCE_PRE_BLKLVL_B,
        };

        /* Чистый старт: выключаем статистику, если она осталась от прошлой попытки. */
        StatsBlock::disableAll();

        bool ok = true;
        for (uint8_t i = 0; ok && i < StatsBlock::ChannelCount; ++i)
            ok = StatsBlock::configureChannel(i, sources[i]) && StatsBlock::enableChannel(i);

        if (ok)
            ok = StatsBlock::configureArea(0, 0, width, height) && StatsBlock::enableArea();

        /* Ждём несколько полных кадров, чтобы статистика успела накопить
           данные именно по нашей области. */
        if (ok)
            ok = StatsBlock::waitFrames(3);

        uint32_t accu[StatsBlock::ChannelCount] = {};
        if (ok)
            ok = StatsBlock::readAll(accu);

        StatsBlock::disableAll();
        RETURN_IF_FALSE(ok);

        /* ACU = сумма / 256. Для RGGB-подобной мозаики:
           R = N/4, G = N/2, B = N/4 пикселей.
           Статистика DCMIPP 8-битная (бины 4..251), поэтому BLC = avg напрямую. */
        const uint64_t pixels = uint64_t(width) * height;
        const uint64_t counts[3] = {pixels / 4u, pixels / 2u, pixels / 4u};
        uint32_t avg[3] = {};

        for (uint8_t i = 0; i < 3; ++i) {
            RETURN_IF_ZERO(counts[i]);
            avg[i] = uint32_t((uint64_t(accu[i]) * 256u + counts[i] / 2u) / counts[i]);
        }

        /* Если даже зелёный канал в среднем слишком светлый, это не тёмная
           сцена — калибровать по ней нельзя. */
        RETURN_IF_TRUE(avg[1] > 64u);

        uint8_t blc[3];
        for (uint8_t i = 0; i < 3; ++i) {
            const uint32_t value = avg[i];
            blc[i] = uint8_t(value > 255u ? 255u : value);
        }

        IspTypes::Config config = {};
        config.blackLevel = IspTypes::BlackLevel::make(blc[0], blc[1], blc[2]);

        RETURN_IF_FALSE(isp.blc().config(&config.blackLevel));
        RETURN_IF_FALSE(isp.blc().enable());

        *red = blc[0];
        *green = blc[1];
        *blue = blc[2];
        return true;
    }
};
