#include "cam.hpp"
#include "../macro.hpp"

bool Cam::init()
{
    RETURN_IF_FALSE(i2c.init());
    RETURN_IF_FALSE(csi.init());
    return sensor.Init();
}

void Cam::setFrameSize(uint32_t w, uint32_t h)
{
    frameWidth = w;
    frameHeight = h;
    yLen = w * h;
    cLen = yLen / 4;
}

bool Cam::config(uint32_t addr, uint32_t width, uint32_t height, VideoFormat format)
{
    RETURN_IF_ZERO(addr);
    RETURN_IF_ZERO(width);
    RETURN_IF_ZERO(height);

    if (format == VideoFormat::Rgb565)
        return csi.configAddress(addr);

    const uint32_t yLen = width * height;
    const uint32_t cLen = yLen / 4;
    const uint32_t vAddr = addr + yLen;
    const uint32_t uAddr = vAddr + cLen;
    const DCMIPP_FullPlanarDstAddressTypeDef planes = {addr, vAddr, uAddr};
    return csi.configAddress(&planes);
}

bool Cam::startCapture()
{
    RETURN_IF_FALSE(sensor.SetStream(true));
    RETURN_IF_FALSE(csi.enableCapture());
    return true;
}

bool Cam::startStream()
{
    RETURN_IF_FALSE(sensor.SetStream(true));
    RETURN_IF_FALSE(csi.enableStream());
    return true;
}

bool Cam::stop()
{
    RETURN_IF_FALSE(csi.disableStream());
    RETURN_IF_FALSE(sensor.SetStream(false));
    return true;
}

void Cam::fillModeConfig(IspTypes::Config &cfg, uint32_t inW, uint32_t inH, uint32_t outW,
                         uint32_t outH, uint32_t cropStart, uint32_t cropSize, IspTypes::Out fmt)
{
    cfg.wInp = uint16_t(inW);
    cfg.hInp = uint16_t(inH);
    cfg.wOut = outW;
    cfg.hOut = outH;
    cfg.fmt = fmt;

    cfg.cs.hStart = 0;
    cfg.cs.vStart = cropStart;
    cfg.cs.hSize = inW;
    cfg.cs.vSize = cropSize;

    cfg.ds.hInp = inW;
    cfg.ds.vInp = cropSize;
    cfg.ds.hOut = outW;
    cfg.ds.vOut = outH;
}

bool Cam::configureVideoMode(const OutputResolution &res, VideoFormat format, IspTypes::Config &cfg)
{
    setFrameSize(res.width, res.height);
    RETURN_IF_FALSE(config(rawImageAddr(), frameWidth, frameHeight, format));

    fillModeConfig(cfg, res.sensorWidth, res.sensorHeight, res.width, res.height, res.cropStart,
                   res.cropHeight,
                   format == VideoFormat::Rgb565 ? IspTypes::Out::Rgb565 : IspTypes::Out::Yuv420);
    return true;
}

bool Cam::configurePreviewMode(uint32_t outW, uint32_t outH, uint32_t inW, uint32_t inH,
                               IspTypes::Config &cfg)
{
    RETURN_IF_ZERO(outW);
    RETURN_IF_ZERO(outH);
    RETURN_IF_ZERO(inW);
    RETURN_IF_ZERO(inH);

    uint32_t cropH = uint32_t((uint64_t(inW) * outH + outW / 2u) / outW);
    cropH = (cropH + 1u) & ~1u;
    if (cropH > inH)
        cropH = inH;
    const uint32_t cropStart = ((inH - cropH) / 2u) & ~1u;

    fillModeConfig(cfg, inW, inH, outW, outH, cropStart, cropH, IspTypes::Out::Rgb565);
    return true;
}
