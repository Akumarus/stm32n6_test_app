#pragma once
#include "../../../../macro.hpp"

template <class Isp>
class BpcAuto {
  public:
    static bool set(Isp &isp, bool on)
    {
        autoEnable = on;
        autoLpf = 0;

        if (on)
            return isp.configBadPixel(0);

        return true;
    }

    static bool step(Isp &isp, uint32_t gainMdb)
    {
        RETURN_IF_FALSE(autoEnable && isp.badPixelEnabled());

        uint32_t bad = 0;
        RETURN_IF_FALSE(isp.readBadPixelCount(&bad));

        if (autoLpf == 0)
            autoLpf = bad;
        else
            autoLpf = (autoLpf * 3u + bad) / 4u;

        /* Нет ни одного исправленного пикселя — нет причин усиливать фильтр.
           Иначе на чистой матрице STRENGTH уходит в максимум и начинает
           «исправлять» тонкие светлые линии и края объектов. */
        RETURN_IF_ZERO(autoLpf);

        uint32_t gainCode = gainMdb / 300u;
        CLAMP_VALUE(gainCode, 0u, 100u);

        /* Чем выше gain, тем больше шумных «плохих» пикселей допустимо. */
        const uint32_t maxBad = 100u + gainCode * 4u;
        const uint32_t minBad = 30u + gainCode;
        const uint32_t maxStrength = 3u + gainCode / 50u; /* 3..5, не 7 */

        const uint32_t currentStrength = isp.badPixelStrength();
        uint32_t strength = currentStrength;
        if (autoLpf > maxBad && strength > 0u)
            --strength;
        else if (autoLpf < minBad && strength < maxStrength)
            ++strength;

        RETURN_IF_TRUE(strength == currentStrength);

        return isp.configBadPixel(strength);
    }

    static bool isEnabled() { return autoEnable; }

  private:
    static inline bool autoEnable = false;
    static inline uint32_t autoLpf = 0;
};
