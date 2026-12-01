#pragma once
#include <cstdint>

class Stream {
  public:
    Stream() {}
    ~Stream() {}

  private:
    struct Header
    {
        char magic[4];
        uint16_t w, h;
        uint32_t size;
        uint32_t id;
    };

    Header header;
};