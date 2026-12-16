#pragma once
#include "dcmipp.h"
#include "isp/pipe.hpp"

using IspPipe0 = Stm32Pipe<&hdcmipp, DCMIPP_PIPE0>;
using IspPipe1 = Stm32Pipe<&hdcmipp, DCMIPP_PIPE1>;
using IspPipe2 = Stm32Pipe<&hdcmipp, DCMIPP_PIPE2>;
