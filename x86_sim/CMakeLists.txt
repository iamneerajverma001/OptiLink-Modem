cmake_minimum_required(VERSION 3.16)
project(OptiLink_x86_Sim C)

set(CMAKE_C_STANDARD 99)

# Define platform
add_definitions(-DLIFI_PLATFORM_X86)

# Includes
include_directories(
    ../common
    ../TX.V4/Core/Inc
    ../RX.V4/Core/Inc
    ../platform/x86
)

# Source files (excluding main.c from TX and RX)
file(GLOB COMMON_SRC "../common/*.c")
file(GLOB TX_SRC "../TX.V4/Core/Src/*.c")
list(REMOVE_ITEM TX_SRC "${CMAKE_CURRENT_SOURCE_DIR}/../TX.V4/Core/Src/main.c")
list(REMOVE_ITEM TX_SRC "${CMAKE_CURRENT_SOURCE_DIR}/../TX.V4/Core/Src/stm32f4xx_it.c")
list(REMOVE_ITEM TX_SRC "${CMAKE_CURRENT_SOURCE_DIR}/../TX.V4/Core/Src/stm32f4xx_hal_msp.c")
list(REMOVE_ITEM TX_SRC "${CMAKE_CURRENT_SOURCE_DIR}/../TX.V4/Core/Src/syscalls.c")
list(REMOVE_ITEM TX_SRC "${CMAKE_CURRENT_SOURCE_DIR}/../TX.V4/Core/Src/sysmem.c")
list(REMOVE_ITEM TX_SRC "${CMAKE_CURRENT_SOURCE_DIR}/../TX.V4/Core/Src/system_stm32f4xx.c")

file(GLOB RX_SRC "../RX.V4/Core/Src/*.c")
list(REMOVE_ITEM RX_SRC "${CMAKE_CURRENT_SOURCE_DIR}/../RX.V4/Core/Src/main.c")
list(REMOVE_ITEM RX_SRC "${CMAKE_CURRENT_SOURCE_DIR}/../RX.V4/Core/Src/stm32f4xx_it.c")
list(REMOVE_ITEM RX_SRC "${CMAKE_CURRENT_SOURCE_DIR}/../RX.V4/Core/Src/stm32f4xx_hal_msp.c")
list(REMOVE_ITEM RX_SRC "${CMAKE_CURRENT_SOURCE_DIR}/../RX.V4/Core/Src/syscalls.c")
list(REMOVE_ITEM RX_SRC "${CMAKE_CURRENT_SOURCE_DIR}/../RX.V4/Core/Src/sysmem.c")
list(REMOVE_ITEM RX_SRC "${CMAKE_CURRENT_SOURCE_DIR}/../RX.V4/Core/Src/system_stm32f4xx.c")

set(HAL_SRC "../platform/x86/lifi_hal_x86.c")

# Executable
add_executable(sim_v4
    x86_sim_main.c
    ${COMMON_SRC}
    ${TX_SRC}
    ${RX_SRC}
    ${HAL_SRC}
)

# Math library
target_link_libraries(sim_v4 m)
