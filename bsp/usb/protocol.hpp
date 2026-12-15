#pragma once
#include <cstdint>

/* Протокол обмена с хостом по USB CDC.

   Команды — ASCII-строки, завершаются \n:
     set-exposure-<мкс>                 — например set-exposure-1500
     set-gain-<мдБ>                     — например set-gain-3000 (3.0 дБ)
     set-exposure-gain-<мкс>,<мдБ>      — экспозиция и усиление одним окном
     set-white-balance-<r>,<g>,<b>      — усиления x1000, например 1500,1000,1800
     set-isp-exposure-<milli>           — цифровая экспозиция DCMIPP, x1000 (1000 = 1x)
     set-black-level-<r>,<g>,<b>        — чёрный уровень ISP, 0..255 на канал
     calibrate-black-level              — один раз измерить BLC по сырой статистике
     set-contrast-enable-<0|1>          — включить/выключить Contrast enhancement
     set-contrast-lut-<l0>,...,<l8>     — 9 коэффициентов LUT 0..63 (16 = 1x)
     set-gamma-enable-<0|1>             — включить/выключить gamma 2.2 (sRGB)
     set-bad-pixel-enable-<0|1>         — включить/выключить BPR
     set-bad-pixel-strength-<0..7>      — ручная агрессивность BPR
     set-bad-pixel-auto-<0|1>           — авто-петля BPR по BADCNT
     get-bad-pixel                      — статус BPR кадром BPR1
     set-sensor-mode-<0|1>              — 0 = 2592x1944, 1 = 1312x972 (binning)
     set-output-mode-<0..3>             — 0 = 640x480, 1 = HD, 2 = FullHD, 3 = 2K
     set-bit-depth-<10|12>              — битность сенсора
     set-video-format-<0|1>             — 0 = RGB565 (VENC делает RGB→YUV),
                                          1 = YUV420 (DCMIPP делает RGB→YUV)

   Команды set-exposure, set-gain и set-white-balance применяются сразу.
   Смена режимов накапливается в обработчике и применяется, когда поток
   кадров свободен. */

/* Заголовок кадра: magic(4) | width u16 | height u16 | size u32 | id u32,
   далее данные кадра. Все поля little-endian. */
struct __attribute__((packed)) FrameHeader
{
    char magic[4];
    uint16_t width;
    uint16_t height;
    uint32_t size;
    uint32_t id;

    const uint8_t *Data() const
    {
        return reinterpret_cast<const uint8_t *>(this);
    }

    uint8_t *Data()
    {
        return reinterpret_cast<uint8_t *>(this);
    }

    uint32_t DataSize() const
    {
        return sizeof(*this);
    }
};

static_assert(sizeof(FrameHeader) == 16, "FrameHeader must be 16 bytes");

/* Размеры сенсора и выходного кадра плюс параметры вертикального кропа
   для выбранного режима сенсора/выхода. */
struct OutputResolution
{
    uint32_t sensorWidth;
    uint32_t sensorHeight;
    uint32_t width;
    uint32_t height;
    uint32_t cropHeight;
    uint32_t cropStart;
};

class ProtocolHandler {
  public:
    virtual ~ProtocolHandler() = default;

    virtual void OnExposure(uint32_t us) = 0;
    virtual void OnGain(uint32_t milliDb) = 0;
    virtual void OnExposureGain(uint32_t us, uint32_t milliDb) = 0;
    virtual void OnWhiteBalance(uint32_t rMilli, uint32_t gMilli, uint32_t bMilli) = 0;
    virtual void OnIspExposure(uint32_t milli) = 0;
    virtual void OnBlackLevel(uint32_t red, uint32_t green, uint32_t blue) = 0;
    virtual void OnBlackLevelCalibrate() = 0;
    virtual void OnContrastEnable(bool on) = 0;
    virtual void OnContrastLut(const uint32_t *lum) = 0;
    virtual void OnGammaEnable(bool on) = 0;
    virtual void OnBadPixelEnable(bool on) = 0;
    virtual void OnBadPixelStrength(uint32_t strength) = 0;
    virtual void OnBadPixelAuto(bool on) = 0;
    virtual void OnBadPixelStatus() = 0;
    virtual void OnSensorMode(uint8_t mode) = 0;
    virtual void OnOutputMode(uint8_t mode) = 0;
    virtual void OnBitDepth(uint8_t bits) = 0;
    virtual void OnVideoFormat(uint8_t format) = 0;
};

class Protocol {
  public:
    enum class FrameStatus : int8_t {
        Error = -1,
        Wait = 0,
        Done = 1,
    };

    /* Читает порцию данных из CDC и разбирает все завершённые строки. */
    void Poll(ProtocolHandler &handler);

    /* Подготавливает JPEG-кадр к отправке и формирует его заголовок. */
    void StartJpegFrame(const uint8_t *data, uint32_t size, uint16_t width, uint16_t height);

    /* Ответ на калибровку BLC: magic BLK1, данные [ok, r, g, b]. */
    void StartBlackLevelFrame(bool ok, uint8_t red, uint8_t green, uint8_t blue);

    /* Статус BPR: magic BPR1, данные [flags, strength, badcnt lo, badcnt hi]. */
    void StartBadPixelFrame(uint8_t flags, uint8_t strength, uint16_t badcnt);

    /* Продвигает отправку кадра. Вызывать в главном цикле, пока IsSending(). */
    FrameStatus PollFrame();

    bool IsSending() const
    {
        return frameState_ != FrameState::Idle;
    }

    /* Переводит режимы сенсора/выхода в размеры и параметры кропа. */
    static OutputResolution ResolveOutput(uint8_t outputMode, uint8_t sensorMode);

  private:
    enum class FrameState : uint8_t {
        Idle,
        SendHeader,
        SendData,
    };

    static void Dispatch(char *line, ProtocolHandler &handler);
    FrameHeader NextJpegHeader(uint16_t width, uint16_t height, uint32_t size);

    uint8_t rx_[64] = {};
    char line_[96] = {};
    uint32_t lineLen_ = 0;

    FrameHeader header_{};
    const uint8_t *frameData_ = nullptr;
    uint32_t frameSize_ = 0;
    uint8_t blackLevelData_[4] = {};
    uint8_t badPixelData_[4] = {};
    FrameState frameState_ = FrameState::Idle;
    uint32_t frameId_ = 0;
};
