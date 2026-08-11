# ════════════════════════════════════════════════════════════════════════════
# OptiLink v4 — Platform selector
#
# HOW TO SWITCH PLATFORM:
#   Change ONE line below (set LIFI_PLATFORM), then rebuild.
#   Nothing else needs to change.
#
# Available platforms:
#   stm32f4   → STM32F4xx (Nucleo, custom board)
#   esp32     → ESP32 / ESP32-S2 / ESP32-S3 (ESP-IDF)
#   rpi       → Raspberry Pi (Linux + WiringPi)
#   x86       → PC simulation (Windows / Linux, no hardware)
# ════════════════════════════════════════════════════════════════════════════

# ↓↓↓  CHANGE THIS ONE LINE  ↓↓↓
set(LIFI_PLATFORM "stm32f4" CACHE STRING "Target platform")
# ↑↑↑  THAT'S IT  ↑↑↑

# ── Validate ─────────────────────────────────────────────────────────────────
set(VALID_PLATFORMS stm32f4 esp32 rpi x86)
if(NOT LIFI_PLATFORM IN_LIST VALID_PLATFORMS)
    message(FATAL_ERROR
        "Unknown LIFI_PLATFORM='${LIFI_PLATFORM}'. Choose: ${VALID_PLATFORMS}")
endif()
message(STATUS "OptiLink platform: ${LIFI_PLATFORM}")

# ── Map platform → source file + compile definition ──────────────────────────
set(PLATFORM_DIR "${CMAKE_CURRENT_LIST_DIR}/../platform")

if(LIFI_PLATFORM STREQUAL "stm32f4")
    set(LIFI_HAL_SRC "${PLATFORM_DIR}/stm32f4/lifi_hal_stm32f4.c")
    set(LIFI_HAL_DEF "LIFI_PLATFORM_STM32F4")

elseif(LIFI_PLATFORM STREQUAL "esp32")
    set(LIFI_HAL_SRC "${PLATFORM_DIR}/esp32/lifi_hal_esp32.c")
    set(LIFI_HAL_DEF "LIFI_PLATFORM_ESP32")

elseif(LIFI_PLATFORM STREQUAL "rpi")
    set(LIFI_HAL_SRC "${PLATFORM_DIR}/rpi/lifi_hal_rpi.c")
    set(LIFI_HAL_DEF "LIFI_PLATFORM_RPI")

elseif(LIFI_PLATFORM STREQUAL "x86")
    set(LIFI_HAL_SRC "${PLATFORM_DIR}/x86/lifi_hal_x86.c")
    set(LIFI_HAL_DEF "LIFI_PLATFORM_X86")
endif()
