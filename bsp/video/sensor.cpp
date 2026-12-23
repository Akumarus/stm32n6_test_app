#include "sensor.hpp"
#include "../imx335/imx335.hpp"
#include "../imx662/imx662.hpp"

Sensor *Sensor::Detect(ISccb &sccb)
{
    uint16_t addr = 0x34;
    if (Imx662::Probe(sccb, addr)) {
        static Imx662 imx662(sccb);
        imx662.SetAddress(addr);
        return &imx662;
    }

    if (Imx335::Probe(sccb, addr)) {
        static Imx335 imx335(sccb);
        return &imx335;
    }

    return nullptr;
}
