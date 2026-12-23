#include "protocol.hpp"
#include "cdc.hpp"
#include <cstring>

namespace {

bool IsSpace(char c)
{
    return c == ' ' || c == '\t';
}

const char *SkipSpace(const char *p)
{
    while (IsSpace(*p))
        ++p;
    return p;
}

bool StartsWith(const char *line, const char *prefix, const char *&rest)
{
    size_t len = strlen(prefix);
    if (strncmp(line, prefix, len) != 0)
        return false;
    rest = line + len;
    return true;
}

bool ParseU32(const char *&p, uint32_t &value)
{
    p = SkipSpace(p);
    if (*p < '0' || *p > '9')
        return false;

    uint32_t v = 0;
    while (*p >= '0' && *p <= '9') {
        uint32_t digit = uint32_t(*p - '0');
        if (v > (UINT32_MAX - digit) / 10u)
            return false;
        v = v * 10u + digit;
        ++p;
    }
    value = v;
    return true;
}

bool ParseU32Arg(const char *p, uint32_t &value)
{
    if (!ParseU32(p, value))
        return false;
    return *SkipSpace(p) == '\0';
}

/* Разбирает список из count чисел через запятую; лишние символы запрещены. */
bool ParseU32List(const char *p, uint32_t *values, uint32_t count)
{
    for (uint32_t i = 0; i < count; ++i) {
        if (i > 0) {
            p = SkipSpace(p);
            if (*p != ',')
                return false;
            ++p;
        }
        if (!ParseU32(p, values[i]))
            return false;
    }
    return *SkipSpace(p) == '\0';
}

} // namespace

FrameHeader Protocol::NextJpegHeader(uint16_t width, uint16_t height, uint32_t size)
{
    FrameHeader header;
    header.magic[0] = 'J';
    header.magic[1] = 'P';
    header.magic[2] = 'G';
    header.magic[3] = '1';
    header.width = width;
    header.height = height;
    header.size = size;
    header.id = frameId_++;
    return header;
}

namespace {

uint32_t RoundDownEven(uint32_t v) { return v & ~1u; }

/* Вписывает прямоугольник с соотношением сторон outW:outH в активную
   область сенсора, выравнивая размеры и начало по чётности (Bayer). */
void FitCrop(uint32_t activeW, uint32_t activeH, uint32_t outW, uint32_t outH,
             uint32_t &cropW, uint32_t &cropH)
{
    uint32_t w = activeW;
    uint32_t h = uint32_t(((uint64_t)activeW * outH + outW / 2u) / outW);
    if (h > activeH) {
        h = activeH;
        w = uint32_t(((uint64_t)activeH * outW + outH / 2u) / outH);
    }
    if (w > activeW)
        w = activeW;
    if (h > activeH)
        h = activeH;
    w = RoundDownEven(w);
    h = RoundDownEven(h);
    if (w < 2u)
        w = 2u;
    if (h < 2u)
        h = 2u;
    cropW = w;
    cropH = h;
}

} // namespace

OutputResolution Protocol::ResolveOutput(uint8_t outputMode, uint8_t sensorMode,
                                         SensorType sensor)
{
    OutputResolution res{};

    if (sensor == SensorType::Imx662) {
        if (sensorMode) {
            /* 2x2 binning: RAW-кадр 968x550, активная область 960x540. */
            res.sensorWidth = 968;
            res.sensorHeight = 550;
            res.activeStartX = 4;
            res.activeStartY = 4;
            res.activeWidth = 960;
            res.activeHeight = 540;
        } else {
            /* All-pixel: RAW-кадр 1936x1100, активная область 1920x1080. */
            res.sensorWidth = 1936;
            res.sensorHeight = 1100;
            res.activeStartX = 8;
            res.activeStartY = 8;
            res.activeWidth = 1920;
            res.activeHeight = 1080;
        }
    } else {
        res.sensorWidth = sensorMode ? 1312 : 2592;
        res.sensorHeight = sensorMode ? 972 : 1944;
        res.activeStartX = 0;
        res.activeStartY = 0;
        res.activeWidth = res.sensorWidth;
        res.activeHeight = res.sensorHeight;
    }

    switch (outputMode) {
        case 3:
            res.width = 2560;
            res.height = 1440;
            break;
        case 2:
            res.width = 1920;
            res.height = 1080;
            break;
        case 1:
            res.width = 1280;
            res.height = 720;
            break;
        default:
            res.width = 640;
            res.height = 480;
            break;
    }

    FitCrop(res.activeWidth, res.activeHeight, res.width, res.height, res.cropWidth,
            res.cropHeight);
    res.cropStartX = (res.activeStartX + (res.activeWidth - res.cropWidth) / 2u) & ~1u;
    res.cropStartY = (res.activeStartY + (res.activeHeight - res.cropHeight) / 2u) & ~1u;
    return res;
}

void Protocol::StartJpegFrame(const uint8_t *data, uint32_t size, uint16_t width, uint16_t height)
{
    if (frameState_ != FrameState::Idle || data == nullptr || size == 0)
        return;

    header_ = NextJpegHeader(width, height, size);
    frameData_ = data;
    frameSize_ = size;
    frameState_ = FrameState::SendHeader;
}

void Protocol::StartBlackLevelFrame(bool ok, uint8_t red, uint8_t green, uint8_t blue)
{
    if (frameState_ != FrameState::Idle)
        return;

    blackLevelData_[0] = ok ? 1u : 0u;
    blackLevelData_[1] = red;
    blackLevelData_[2] = green;
    blackLevelData_[3] = blue;

    header_.magic[0] = 'B';
    header_.magic[1] = 'L';
    header_.magic[2] = 'K';
    header_.magic[3] = '1';
    header_.width = 4;
    header_.height = 1;
    header_.size = sizeof(blackLevelData_);
    header_.id = frameId_++;

    frameData_ = blackLevelData_;
    frameSize_ = sizeof(blackLevelData_);
    frameState_ = FrameState::SendHeader;
}

void Protocol::StartBadPixelFrame(uint8_t flags, uint8_t strength, uint16_t badcnt)
{
    if (frameState_ != FrameState::Idle)
        return;

    badPixelData_[0] = flags;
    badPixelData_[1] = strength;
    badPixelData_[2] = uint8_t(badcnt & 0xFFu);
    badPixelData_[3] = uint8_t(badcnt >> 8);

    header_.magic[0] = 'B';
    header_.magic[1] = 'P';
    header_.magic[2] = 'R';
    header_.magic[3] = '1';
    header_.width = 4;
    header_.height = 1;
    header_.size = sizeof(badPixelData_);
    header_.id = frameId_++;

    frameData_ = badPixelData_;
    frameSize_ = sizeof(badPixelData_);
    frameState_ = FrameState::SendHeader;
}

Protocol::FrameStatus Protocol::PollFrame()
{
    switch (frameState_) {
        case FrameState::Idle:
            return FrameStatus::Done;

        case FrameState::SendHeader: {
            Cdc::Status res = Cdc::write(header_.Data(), header_.DataSize());
            if (res == Cdc::Status::Error) {
                frameState_ = FrameState::Idle;
                return FrameStatus::Error;
            }
            if (res == Cdc::Status::Done)
                frameState_ = FrameState::SendData;
            return FrameStatus::Wait;
        }

        case FrameState::SendData: {
            Cdc::Status res = Cdc::write(const_cast<uint8_t *>(frameData_), frameSize_);
            if (res == Cdc::Status::Error) {
                frameState_ = FrameState::Idle;
                return FrameStatus::Error;
            }
            if (res == Cdc::Status::Done) {
                frameState_ = FrameState::Idle;
                return FrameStatus::Done;
            }
            return FrameStatus::Wait;
        }
    }

    return FrameStatus::Error;
}

void Protocol::Poll(ProtocolHandler &handler)
{
    uint32_t got = 0;
    if (Cdc::read(rx_, sizeof(rx_), &got) != Cdc::Done)
        return;

    for (uint32_t i = 0; i < got; ++i) {
        char c = char(rx_[i]);
        if (c == '\r' || c == '\n') {
            if (lineLen_ > 0) {
                line_[lineLen_] = '\0';
                Dispatch(line_, handler);
                lineLen_ = 0;
            }
        } else if (lineLen_ < sizeof(line_) - 1) {
            line_[lineLen_++] = c;
        } else {
            lineLen_ = 0; /* строка слишком длинная — сбрасываем */
        }
    }
}

void Protocol::Dispatch(char *line, ProtocolHandler &handler)
{
    char *start = line;
    while (IsSpace(*start))
        ++start;

    char *end = start + strlen(start);
    while (end > start && IsSpace(end[-1]))
        --end;
    *end = '\0';

    const char *p = nullptr;
    uint32_t value = 0;

    if (StartsWith(start, "set-exposure-gain-", p)) {
        uint32_t v[2];
        if (ParseU32List(p, v, 2) && v[0] > 0)
            handler.OnExposureGain(v[0], v[1]);
    } else if (StartsWith(start, "set-exposure-", p)) {
        if (ParseU32Arg(p, value) && value > 0)
            handler.OnExposure(value);
    } else if (StartsWith(start, "set-gain-", p)) {
        if (ParseU32Arg(p, value))
            handler.OnGain(value);
    } else if (StartsWith(start, "set-white-balance-", p) || StartsWith(start, "set-wb-", p)) {
        uint32_t v[3];
        if (ParseU32List(p, v, 3) && v[0] > 0 && v[1] > 0 && v[2] > 0)
            handler.OnWhiteBalance(v[0], v[1], v[2]);
    } else if (StartsWith(start, "set-isp-exposure-", p)) {
        if (ParseU32Arg(p, value) && value >= 100u && value <= 8000u)
            handler.OnIspExposure(value);
    } else if (StartsWith(start, "set-black-level-", p) || StartsWith(start, "set-blc-", p)) {
        uint32_t v[3];
        if (ParseU32List(p, v, 3) && v[0] <= 255 && v[1] <= 255 && v[2] <= 255)
            handler.OnBlackLevel(v[0], v[1], v[2]);
    } else if (StartsWith(start, "calibrate-black-level", p) ||
               StartsWith(start, "set-blc-calibrate", p)) {
        if (*SkipSpace(p) == '\0')
            handler.OnBlackLevelCalibrate();
    } else if (StartsWith(start, "set-contrast-enable-", p)) {
        if (ParseU32Arg(p, value) && value <= 1)
            handler.OnContrastEnable(value != 0);
    } else if (StartsWith(start, "set-contrast-lut-", p)) {
        uint32_t v[9];
        if (ParseU32List(p, v, 9)) {
            bool valid = true;
            for (uint32_t i = 0; i < 9; ++i)
                valid = valid && v[i] <= 63u;
            if (valid)
                handler.OnContrastLut(v);
        }
    } else if (StartsWith(start, "set-gamma-enable-", p)) {
        if (ParseU32Arg(p, value) && value <= 1)
            handler.OnGammaEnable(value != 0);
    } else if (StartsWith(start, "set-bad-pixel-enable-", p) ||
               StartsWith(start, "set-bpr-enable-", p)) {
        if (ParseU32Arg(p, value) && value <= 1)
            handler.OnBadPixelEnable(value != 0);
    } else if (StartsWith(start, "set-bad-pixel-strength-", p) ||
               StartsWith(start, "set-bpr-strength-", p)) {
        if (ParseU32Arg(p, value) && value <= 7)
            handler.OnBadPixelStrength(value);
    } else if (StartsWith(start, "set-bad-pixel-auto-", p) ||
               StartsWith(start, "set-bpr-auto-", p)) {
        if (ParseU32Arg(p, value) && value <= 1)
            handler.OnBadPixelAuto(value != 0);
    } else if (StartsWith(start, "get-bad-pixel", p) || StartsWith(start, "get-bpr", p)) {
        if (*SkipSpace(p) == '\0')
            handler.OnBadPixelStatus();
    } else if (StartsWith(start, "set-sensor-mode-", p)) {
        if (ParseU32Arg(p, value) && value <= 1)
            handler.OnSensorMode(uint8_t(value));
    } else if (StartsWith(start, "set-output-mode-", p)) {
        if (ParseU32Arg(p, value) && value <= 3)
            handler.OnOutputMode(uint8_t(value));
    } else if (StartsWith(start, "set-bit-depth-", p)) {
        if (ParseU32Arg(p, value) && (value == 10 || value == 12))
            handler.OnBitDepth(uint8_t(value));
    } else if (StartsWith(start, "set-video-format-", p) ||
               StartsWith(start, "set-color-format-", p)) {
        if (ParseU32Arg(p, value) && value <= 1)
            handler.OnVideoFormat(uint8_t(value));
    }
}
