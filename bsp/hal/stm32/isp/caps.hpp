#pragma once
#include "dcmipp.h"

template <uint32_t Pipe>
struct Stm32PipeCaps;

template <>
struct Stm32PipeCaps<DCMIPP_PIPE0> {
    static constexpr bool bpc = false;
    static constexpr bool blc = false;
    static constexpr bool wb = false;
    static constexpr bool demosaic = false;
    static constexpr bool contrast = false;
    static constexpr bool crop = true;
    static constexpr bool downsize = false;
    static constexpr bool rgb2yuv = false;
    static constexpr bool gamma = false;
    static constexpr bool format = false;
    static constexpr bool stats = false;
};

template <>
struct Stm32PipeCaps<DCMIPP_PIPE1> {
    static constexpr bool bpc = true;
    static constexpr bool blc = true;
    static constexpr bool wb = true;
    static constexpr bool demosaic = true;
    static constexpr bool contrast = true;
    static constexpr bool crop = true;
    static constexpr bool downsize = true;
    static constexpr bool rgb2yuv = true;
    static constexpr bool gamma = true;
    static constexpr bool format = true;
    static constexpr bool stats = true;
};

template <>
struct Stm32PipeCaps<DCMIPP_PIPE2> {
    static constexpr bool bpc = false;
    static constexpr bool blc = false;
    static constexpr bool wb = false;
    static constexpr bool demosaic = false;
    static constexpr bool contrast = false;
    static constexpr bool crop = true;
    static constexpr bool downsize = true;
    static constexpr bool rgb2yuv = false;
    static constexpr bool gamma = true;
    static constexpr bool format = true;
    static constexpr bool stats = false;
};
