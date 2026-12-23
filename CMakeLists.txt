cmake_minimum_required(VERSION 3.22)
include(ExternalProject)

#
# This file is generated only once,
# and is not re-generated if converter is called multiple times.
#
# User is free to modify the file as much as necessary
#

# In order to use CMake for cross-compiling
set(CMAKE_CXX_COMPILER_FORCED "true")

# Set the project name
set(CMAKE_PROJECT_NAME stm32n6)

# Core project settings
project(${CMAKE_PROJECT_NAME})

# Сенсор камеры: auto (определить по I2C), imx335 или imx662.
set(CAMERA_SENSOR "auto" CACHE STRING "Camera sensor: auto, imx335 or imx662")
set_property(CACHE CAMERA_SENSOR PROPERTY STRINGS auto imx335 imx662)

# Include external project file
include("mx-generated.cmake")

