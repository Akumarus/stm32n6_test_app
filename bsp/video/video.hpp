#pragma once
#include "../hal/core/isp_base.hpp"
#include "../hal/stm32/csi.hpp"
#include "../hal/stm32/i2c.hpp"
#include "../imx335/imx335.hpp"
#include "../macro.hpp"
#include "../sccb/sccb.hpp"
#include <cstdint>

template <class Isp>
class Video {
  public:
    Video() : sccb(i2c), sensor(sccb)
    {
        config_.inp = IspTypes::Inp::Rggb;
        config_.bits = 10;
        config_.wb = IspTypes::WBGain(1930, 1000, 1780);
    }

    /* Инициализация видео-тракта: камеры (сенсор/CSI + Pipe2) или дисплея (Pipe3). */
    bool init(const OutputResolution &res, VideoFormat format, uint32_t bufferAddr = 0x90000000u)
    {
        if constexpr (requires(Isp &i, uint32_t addr) { i.enablePipe2(addr); }) {
            RETURN_IF_ZERO(res.sensorWidth);
            RETURN_IF_ZERO(res.sensorHeight);
            RETURN_IF_ZERO(res.width);
            RETURN_IF_ZERO(res.height);

            uint32_t cropH =
                uint32_t((uint64_t(res.sensorWidth) * res.height + res.width / 2u) / res.width);
            cropH = (cropH + 1u) & ~1u;
            if (cropH > res.sensorHeight)
                cropH = res.sensorHeight;
            const uint32_t cropStart = ((res.sensorHeight - cropH) / 2u) & ~1u;

            fillModeConfig(res.sensorWidth, res.sensorHeight, res.width, res.height, cropStart,
                           cropH, IspTypes::Out::Rgb565);
            RETURN_IF_FALSE(pipe.config(config_));
            RETURN_IF_FALSE(pipe.enable());
            return pipe.enablePipe2(bufferAddr);
        } else {
            RETURN_IF_FALSE(i2c.init());
            RETURN_IF_FALSE(csi.init());
            RETURN_IF_FALSE(sensor.Init());
            RETURN_IF_FALSE(sensor.SetExposure(30000));

            frameBuffer_ = reinterpret_cast<uint8_t *>(bufferAddr);
            return configure(res, format);
        }
    }

    /* Переконфигурация камеры при смене режима сенсора/выхода. */
    bool configure(const OutputResolution &res, VideoFormat format)
    {
        setFrameSize(res.width, res.height);
        RETURN_IF_FALSE(configAddress(format));

        fillModeConfig(res.sensorWidth, res.sensorHeight, res.width, res.height, res.cropStart,
                       res.cropHeight,
                       format == VideoFormat::Rgb565 ? IspTypes::Out::Rgb565
                                                     : IspTypes::Out::Yuv420);
        RETURN_IF_FALSE(pipe.config(config_));
        return pipe.enable();
    }

    Isp &isp() { return pipe; }
    IspTypes::Config &config() { return config_; }

    uint32_t width() const { return frameWidth; }
    uint32_t height() const { return frameHeight; }
    uint8_t *frameBuffer() { return frameBuffer_; }
    uint32_t rawImageYLen() const { return yLen; }
    uint32_t rawImageCLen() const { return cLen; }

    bool configBitDepth(uint8_t bits) { return csi.configBitDepth(bits); }
    bool setMode(uint8_t mode, uint8_t bits = 10) { return sensor.SetMode(mode, bits); }
    bool setExposure(uint32_t us) { return sensor.SetExposure(us); }
    bool setGain(uint32_t mDb) { return sensor.SetGain(mDb); }
    bool setExposureGain(uint32_t us, uint32_t mDb) { return sensor.SetExposureGain(us, mDb); }
    uint32_t gainMdb() const { return sensor.GainMdb(); }

    bool startCapture()
    {
        RETURN_IF_FALSE(sensor.SetStream(true));
        RETURN_IF_FALSE(csi.enableCapture());
        return true;
    }

    bool startStream()
    {
        RETURN_IF_FALSE(sensor.SetStream(true));
        RETURN_IF_FALSE(csi.enableStream());
        return true;
    }

    bool stop()
    {
        RETURN_IF_FALSE(csi.disableStream());
        RETURN_IF_FALSE(sensor.SetStream(false));
        return true;
    }

  private:
    void setFrameSize(uint32_t w, uint32_t h)
    {
        frameWidth = w;
        frameHeight = h;
        yLen = w * h;
        cLen = yLen / 4;
    }

    uint32_t rawImageAddr() const { return uint32_t(uintptr_t(frameBuffer_)); }

    bool configAddress(VideoFormat format)
    {
        const uint32_t addr = rawImageAddr();
        RETURN_IF_ZERO(addr);
        RETURN_IF_ZERO(frameWidth);
        RETURN_IF_ZERO(frameHeight);

        if (format == VideoFormat::Rgb565)
            return csi.configAddress(addr);

        const uint32_t vAddr = addr + yLen;
        const uint32_t uAddr = vAddr + cLen;
        const DCMIPP_FullPlanarDstAddressTypeDef planes = {addr, vAddr, uAddr};
        return csi.configAddress(&planes);
    }

    void fillModeConfig(uint32_t inW, uint32_t inH, uint32_t outW, uint32_t outH,
                        uint32_t cropStart, uint32_t cropSize, IspTypes::Out fmt)
    {
        config_.wInp = uint16_t(inW);
        config_.hInp = uint16_t(inH);
        config_.wOut = outW;
        config_.hOut = outH;
        config_.fmt = fmt;

        config_.cs = IspTypes::CropSize(0, cropStart, inW, cropSize);
        config_.ds = IspTypes::DownSize(inW, cropSize, outW, outH);
    }

    I2c1 i2c;
    Sccb<I2c1> sccb;
    Imx335 sensor;
    Csi1 csi;

    Isp pipe;
    IspTypes::Config config_ = {};
    uint8_t *frameBuffer_ = reinterpret_cast<uint8_t *>(0x90000000u);
    uint32_t frameWidth = 640;
    uint32_t frameHeight = 480;
    uint32_t yLen = frameWidth * frameHeight;
    uint32_t cLen = yLen / 4;
};
