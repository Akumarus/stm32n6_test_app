#pragma once
#include "../hal/core/isp_base.hpp"
#include "../hal/stm32/csi.hpp"
#include "../macro.hpp"
#include <cstdint>

template <class Isp>
class Video {
  public:
    bool init(const OutputResolution &res, VideoFormat format, uint32_t bufferAddr = 0x90000000u)
    {
        frameBuffer_ = reinterpret_cast<uint8_t *>(bufferAddr);
        setFrameSize(res.width, res.height);

        const IspTypes::Out fmt =
            format == VideoFormat::Rgb565 ? IspTypes::Out::Rgb565 : IspTypes::Out::Yuv420;
        const IspTypes::CropSize cs(0, res.cropStart, res.sensorWidth, res.cropHeight);
        const IspTypes::DownSize ds(res.sensorWidth, res.cropHeight, res.width, res.height);
        config_ = IspTypes::Config(config_, uint16_t(res.sensorWidth), uint16_t(res.sensorHeight),
                                   res.width, res.height, fmt, cs, ds);

        RETURN_IF_FALSE(pipe.config(config_));
        RETURN_IF_FALSE(pipe.enable());
        RETURN_IF_FALSE(configAddress(format));
        return true;
    }

    Isp &isp() { return pipe; }
    Csi1 &csi() { return csi_; }
    IspTypes::Config &config() { return config_; }

    uint32_t width() const { return frameWidth; }
    uint32_t height() const { return frameHeight; }
    uint8_t *frameBuffer() const { return frameBuffer_; }
    uint32_t rawImageAddr() const { return uint32_t(uintptr_t(frameBuffer_)); }
    uint32_t rawImageYLen() const { return yLen; }
    uint32_t rawImageCLen() const { return cLen; }

  private:
    void setFrameSize(uint32_t w, uint32_t h)
    {
        frameWidth = w;
        frameHeight = h;
        yLen = w * h;
        cLen = yLen / 4;
    }

    bool configAddress(VideoFormat format)
    {
        const uint32_t addr = rawImageAddr();
        RETURN_IF_ZERO(addr);
        RETURN_IF_ZERO(frameWidth);
        RETURN_IF_ZERO(frameHeight);

        if (format == VideoFormat::Rgb565)
            return csi_.configAddress(addr);

        const uint32_t vAddr = addr + yLen;
        const uint32_t uAddr = vAddr + cLen;
        const DCMIPP_FullPlanarDstAddressTypeDef planes = {addr, vAddr, uAddr};
        return csi_.configAddress(&planes);
    }

    Isp pipe;
    Csi1 csi_;
    IspTypes::Config config_ = {};
    uint8_t *frameBuffer_ = reinterpret_cast<uint8_t *>(0x90000000u);
    uint32_t frameWidth = 640;
    uint32_t frameHeight = 480;
    uint32_t yLen = frameWidth * frameHeight;
    uint32_t cLen = yLen / 4;
};
