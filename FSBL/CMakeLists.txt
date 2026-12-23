cmake_minimum_required(VERSION 3.22)

#
# This file is generated only once,
# and is not re-generated if converter is called multiple times.
#
# User is free to modify the file as much as necessary
#

# Setup compiler settings
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)

# Define the build type
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Debug")
endif()

message("Build type: " ${CMAKE_BUILD_TYPE})

# Enable compile command to ease indexing with e.g. clangd
set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)

# Compiler options
set(STM32_MCU_FLAGS  "-mcpu=cortex-m55 -mfpu=fpv5-d16 -mfloat-abi=hard -mcmse " )

#Linker options
set(STM32_LINKER_SCRIPT STM32N657XX_AXISRAM2_fsbl.ld)
set(STM32_LINKER_OPTION  )

# Set the project name
set(CMAKE_PROJECT_NAME stm32n6_FSBL)
project(${CMAKE_PROJECT_NAME})

# Create an executable object type
add_executable(${CMAKE_PROJECT_NAME})

# Include mx-generated
include("mx-generated.cmake")


# In order to use CMake for cross-compiling
set(CMAKE_CXX_COMPILER_FORCED "true")

# Camera sensor selection: auto (detect via I2C), imx335 or imx662.
set(CAMERA_SENSOR "auto" CACHE STRING "Camera sensor: auto, imx335 or imx662")
set_property(CACHE CAMERA_SENSOR PROPERTY STRINGS auto imx335 imx662)

# Add project symbols (macros)
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined symbols
)

if(CAMERA_SENSOR STREQUAL "imx662")
    target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE CAMERA_SENSOR_FORCE_IMX662=1)
elseif(CAMERA_SENSOR STREQUAL "imx335")
    target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE CAMERA_SENSOR_FORCE_IMX335=1)
elseif(NOT CAMERA_SENSOR STREQUAL "auto")
    message(FATAL_ERROR "Unknown CAMERA_SENSOR='${CAMERA_SENSOR}' (use auto, imx335 or imx662)")
endif()

# Enable CMake support for ASM and C languages
enable_language(C ASM)

# Add include paths
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../bsp/imx335
    ${CMAKE_CURRENT_SOURCE_DIR}/../bsp/imx662
    ${CMAKE_CURRENT_SOURCE_DIR}/../bsp/sccb
    ${CMAKE_CURRENT_SOURCE_DIR}/../bsp/hal
    ${CMAKE_CURRENT_SOURCE_DIR}/../bsp/hal/core
    ${CMAKE_CURRENT_SOURCE_DIR}/../bsp/hal/stm32
    ${CMAKE_CURRENT_SOURCE_DIR}/../bsp/usb
    ${CMAKE_CURRENT_SOURCE_DIR}/../Middlewares/ST/VideoEncoder_EWL
    ${CMAKE_CURRENT_SOURCE_DIR}/../Middlewares/Third_Party/VideoEncoder/inc
    ${CMAKE_CURRENT_SOURCE_DIR}/../Middlewares/Third_Party/VideoEncoder/source/common
    ${CMAKE_CURRENT_SOURCE_DIR}/../Middlewares/Third_Party/VideoEncoder/source/jpeg
    ${CMAKE_CURRENT_SOURCE_DIR}/../Drivers/BSP/STM32N6570-DK
    ${CMAKE_CURRENT_SOURCE_DIR}/../Drivers/BSP/Components/Common
)

# Add sources to executable
target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../bsp/hal/jpeg.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../bsp/hal/display.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../bsp/hal/ui.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../bsp/hal/stm32/csi.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../bsp/usb/cdc.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../bsp/usb/protocol.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../bsp/video/cam.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../bsp/usb/camera_command_handler.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../bsp/app.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../bsp/main.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../bsp/psram.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../bsp/imx335/imx335.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../bsp/imx662/imx662.cpp

    ${CMAKE_CURRENT_SOURCE_DIR}/../Middlewares/ST/VideoEncoder_EWL/ewl_impl.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../Middlewares/Third_Party/VideoEncoder/source/common/encasiccontroller.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../Middlewares/Third_Party/VideoEncoder/source/common/encasiccontroller_v2.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../Middlewares/Third_Party/VideoEncoder/source/common/encswhwregisters.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../Middlewares/Third_Party/VideoEncoder/source/common/encpreprocess.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../Middlewares/Third_Party/VideoEncoder/source/jpeg/EncJpeg.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../Middlewares/Third_Party/VideoEncoder/source/jpeg/EncJpegCodeFrame.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../Middlewares/Third_Party/VideoEncoder/source/jpeg/EncJpegInit.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../Middlewares/Third_Party/VideoEncoder/source/jpeg/EncJpegPutBits.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../Middlewares/Third_Party/VideoEncoder/source/jpeg/JpegEncApi.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../Drivers/STM32N6xx_HAL_Driver/Src/stm32n6xx_ll_venc.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../Drivers/STM32N6xx_HAL_Driver/Src/stm32n6xx_hal_ltdc.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../Drivers/STM32N6xx_HAL_Driver/Src/stm32n6xx_hal_ltdc_ex.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../Drivers/STM32N6xx_HAL_Driver/Src/stm32n6xx_hal_dma2d.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../Drivers/BSP/STM32N6570-DK/stm32n6570_discovery_lcd.c
)

# Link directories setup
target_link_directories(${CMAKE_PROJECT_NAME} PRIVATE

)

# Add linked libraries
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined libraries
)

# Remove wrong libob.a library dependency when using cpp files
list(REMOVE_ITEM CMAKE_C_IMPLICIT_LINK_LIBRARIES ob)

# Validate that STM32CubeMX code is compatible with C standard
if((CMAKE_C_STANDARD EQUAL 90) OR (CMAKE_C_STANDARD EQUAL 99))
    message(ERROR "Generated code requires C11 or higher")
endif()









