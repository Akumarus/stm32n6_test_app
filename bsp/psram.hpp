#pragma once
#include <cstdint>

class Psram {
  public:
    bool Init(void);
    bool WriteReg(uint32_t address, const uint8_t value[2]);
    bool ReadReg(uint32_t address, uint8_t value[2], uint32_t latancy);
    bool MemMap(void);

  private:
    static inline uint32_t CmdRead = 0x00;
    static inline uint32_t CmdWrite = 0x80;
    static inline uint32_t CmdReadReg = 0x40;
    static inline uint32_t CmdWriteReg = 0xC0;

    static inline uint32_t Mr0 = 0x00000000;
    static inline uint32_t Mr4 = 0x00000004;
    static inline uint32_t Mr8 = 0x00000008;

    static inline uint32_t DummyCycles = 6;
    static inline uint32_t BufferSize = 10240;

    bool HwConfigure(void);
    bool RegConfigure(void);
    bool MemConfigure(void);
};