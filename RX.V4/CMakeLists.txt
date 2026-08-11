cmake_minimum_required(VERSION 3.22)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Debug")
endif()

set(CMAKE_PROJECT_NAME RX)
set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)

project(${CMAKE_PROJECT_NAME})
message("Build type: " ${CMAKE_BUILD_TYPE})

enable_language(C ASM)
add_executable(${CMAKE_PROJECT_NAME})

# ── Platform selector ───────────────────────────────────────────────────────
include(${CMAKE_CURRENT_SOURCE_DIR}/../cmake/platform_select.cmake)

# STM32CubeMX HAL (only for stm32f4)
if(LIFI_PLATFORM STREQUAL "stm32f4")
    add_subdirectory(cmake/stm32cubemx)
endif()

# ── OptiLink v4 RX sources ──────────────────────────────────────────────────
set(COMMON_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../common")

target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    # Platform HAL (auto-selected)
    ${LIFI_HAL_SRC}
    # RX-specific
    Core/Src/main.c
    Core/Src/rx_hw.c
    Core/Src/rx_dsp.c
    Core/Src/rx_sync.c
    Core/Src/rx_dpll.c
    Core/Src/rx_demod.c
    Core/Src/rx_mac.c
    Core/Src/rx_amc.c
    Core/Src/rx_diag.c

    # Shared common library
    ${COMMON_DIR}/lifi_config.c
    ${COMMON_DIR}/lifi_crc.c
    ${COMMON_DIR}/lifi_line_codec.c
    ${COMMON_DIR}/lifi_modulation.c
    ${COMMON_DIR}/lifi_frame.c
    ${COMMON_DIR}/lifi_fec.c
    ${COMMON_DIR}/lifi_interleave.c
)

# ── Include directories ─────────────────────────────────────────────────────
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
    Core/Inc
    ${COMMON_DIR}
)

# ── Compile definitions ─────────────────────────────────────────────────────
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
    ${LIFI_HAL_DEF}
    $<$<STREQUAL:${LIFI_PLATFORM},stm32f4>:USE_HAL_DRIVER>
    $<$<STREQUAL:${LIFI_PLATFORM},stm32f4>:STM32F412Zx>
)

# ── Compiler flags ──────────────────────────────────────────────────────────
target_compile_options(${CMAKE_PROJECT_NAME} PRIVATE
    -mcpu=cortex-m4
    -mthumb
    -mfpu=fpv4-sp-d16
    -mfloat-abi=hard
    -fdata-sections
    -ffunction-sections
    -Wall
    -Wextra
    $<$<CONFIG:Debug>:-g3 -O0>
    $<$<CONFIG:Release>:-O2>
)

target_link_options(${CMAKE_PROJECT_NAME} PRIVATE
    -mcpu=cortex-m4
    -mthumb
    -mfpu=fpv4-sp-d16
    -mfloat-abi=hard
    -T${CMAKE_CURRENT_SOURCE_DIR}/STM32F412xx_FLASH.ld
    -Wl,--gc-sections
    -Wl,--print-memory-usage
    -Wl,-Map=${CMAKE_PROJECT_NAME}.map
)

list(REMOVE_ITEM CMAKE_C_IMPLICIT_LINK_LIBRARIES ob)

target_link_libraries(${CMAKE_PROJECT_NAME}
    stm32cubemx
    m         # math library for DSP (log10, sqrt, fabsf)
)
