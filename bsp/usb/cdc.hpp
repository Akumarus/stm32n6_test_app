#pragma once
extern "C" {
#include "ux_api.h"
#include "ux_device_class_cdc_acm.h"
}
#include <cstdint>

class Cdc {
  public:
    enum Status {
        Error = -1,
        Wait = 0,
        Done = 1,
    };

    Cdc() = delete;

    static void Init();
    static Status read(uint8_t *buf, uint32_t len, uint32_t *received = nullptr);
    static Status write(uint8_t *buf, uint32_t len);

  private:
};