#pragma once
#include "../hal/core/isp_base.hpp"
#include "../hal/stm32/csi.hpp"
#include "../macro.hpp"
#include <cstdint>

template <class Isp>
class Video {
  public:
    static constexpr uint32_t Pipe = Isp::pipeId;
    static constexpr uint32_t Channel =
        (Pipe == DCMIPP_PIPE2) ? DCMIPP_VIRTUAL_CHANNEL1 : DCMIPP_VIRTUAL_CHANNEL0;

    bool init(const OutputResolution &res, VideoFormat format, uint32_t bufferAddr = 0x90000000u)
    {
        frameBuffer_ = reinterpret_cast<uint8_t *>(bufferAddr);
        setFrameSize(res.width, res.height);

        const IspTypes::Out fmt =
            format == VideoFormat::Rgb565 ? IspTypes::Out::Rgb565 : IspTypes::Out::Yuv420;
        const IspTypes::CropSize cs(res.cropStartX, res.cropStartY, res.cropWidth,
                                    res.cropHeight);
        const IspTypes::DownSize ds(res.cropWidth, res.cropHeight, res.width, res.height);
        config_ = IspTypes::Config(config_, uint16_t(res.sensorWidth), uint16_t(res.sensorHeight),
                                   res.width, res.height, fmt, cs, ds);

        RETURN_IF_FALSE(csi_.applyPhyBitrate());
        RETURN_IF_FALSE(csi_.setBits(config_.bits));
        RETURN_IF_FALSE(pipe.config(config_));
        RETURN_IF_FALSE(pipe.enable());
        RETURN_IF_FALSE(configAddress(format));
        hdr_ = false;
        if constexpr (Pipe == DCMIPP_PIPE2)
            RETURN_IF_FALSE(csi_.enableShare());
        return true;
    }

    /* Настройка Pipe1 для аппаратного HDR: два чередующихся буфера
       принимают кадры VC0/VC1 (Clear HDR). Pipe2 в этом режиме не используется. */
    bool initHdr(const OutputResolution &res, VideoFormat format, uint32_t buffer0,
                 uint32_t buffer1)
    {
        RETURN_IF_TRUE(Pipe != DCMIPP_PIPE1);
        RETURN_IF_ZERO(buffer0);
        RETURN_IF_ZERO(buffer1);
        RETURN_IF_TRUE((buffer0 & 0xFu) != 0u);
        RETURN_IF_TRUE((buffer1 & 0xFu) != 0u);

        frameBuffer_ = reinterpret_cast<uint8_t *>(buffer0);
        hdrAddr0_ = buffer0;
        hdrAddr1_ = buffer1;
        setFrameSize(res.width, res.height);

        const IspTypes::Out fmt =
            format == VideoFormat::Rgb565 ? IspTypes::Out::Rgb565 : IspTypes::Out::Yuv420;
        const IspTypes::CropSize cs(res.cropStartX, res.cropStartY, res.cropWidth,
                                    res.cropHeight);
        const IspTypes::DownSize ds(res.cropWidth, res.cropHeight, res.width, res.height);
        config_ = IspTypes::Config(config_, uint16_t(res.sensorWidth), uint16_t(res.sensorHeight),
                                   res.width, res.height, fmt, cs, ds);

        RETURN_IF_FALSE(csi_.applyPhyBitrate());
        RETURN_IF_FALSE(csi_.setBits(config_.bits, true));
        RETURN_IF_FALSE(pipe.config(config_));
        RETURN_IF_FALSE(pipe.enable());
        hdr_ = true;
        return true;
    }

    bool initCsi() { return csi_.init(); }
    void setPhyBitrate(uint32_t bitrate) { csi_.setPhyBitrate(bitrate); }
    bool startCapture() { return start(DCMIPP_MODE_SNAPSHOT); }
    bool startStream() { return start(DCMIPP_MODE_CONTINUOUS); }
    bool startHdrCapture()
    {
        RETURN_IF_FALSE(hdr_);
        csi_.clearReady();
        RETURN_IF_FALSE(csi_.startHdr(Pipe, hdrAddr0_, hdrAddr1_));
        return true;
    }

    bool stop()
    {
        RETURN_IF_FALSE(csi_.stop(Pipe, Channel));
        hdr_ = false;
        if constexpr (Pipe == DCMIPP_PIPE2)
            RETURN_IF_FALSE(csi_.disableShare());
        return true;
    }

    Isp &isp() { return pipe; }
    IspTypes::Config &config() { return config_; }

    uint32_t width() const { return frameWidth; }
    uint32_t height() const { return frameHeight; }
    uint8_t *frameBuffer() const { return frameBuffer_; }
    uint32_t rawImageAddr() const { return uint32_t(uintptr_t(frameBuffer_)); }
    uint32_t rawImageYLen() const { return yLen; }
    uint32_t rawImageCLen() const { return cLen; }

  private:
    bool start(uint32_t mode)
    {
        csi_.clearReady();
        if (fullPlanar_)
            RETURN_IF_FALSE(csi_.start(Pipe, Channel, &fullAddr_, mode));
        else
            RETURN_IF_FALSE(csi_.start(Pipe, Channel, singleAddr_, mode));
        return true;
    }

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

        singleAddr_ = addr;
        fullPlanar_ = format != VideoFormat::Rgb565;
        if (fullPlanar_) {
            const uint32_t vAddr = addr + yLen;
            const uint32_t uAddr = vAddr + cLen;
            fullAddr_ = {addr, vAddr, uAddr};
        }
        return true;
    }

    Isp pipe;
    Csi<Isp::handle> csi_;
    IspTypes::Config config_ = {};
    uint32_t singleAddr_ = 0;
    DCMIPP_FullPlanarDstAddressTypeDef fullAddr_ = {};
    bool fullPlanar_ = false;
    uint8_t *frameBuffer_ = reinterpret_cast<uint8_t *>(0x90000000u);
    uint32_t frameWidth = 640;
    uint32_t frameHeight = 480;
    uint32_t yLen = frameWidth * frameHeight;
    uint32_t cLen = yLen / 4;
    bool hdr_ = false;
    uint32_t hdrAddr0_ = 0;
    uint32_t hdrAddr1_ = 0;
};
