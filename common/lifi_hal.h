/**
 * @file    lifi_hal.h
 * @brief   OptiLink v4 — Universal Hardware Abstraction Layer
 *
 * ╔══════════════════════════════════════════════════════════╗
 * ║  THIS IS THE ONLY FILE THE UPPER LAYERS EVER INCLUDE.   ║
 * ║  Implement ALL functions below in ONE platform file:     ║
 * ║    platform/stm32f4/lifi_hal_stm32f4.c  (current)       ║
 * ║    platform/esp32/lifi_hal_esp32.c                       ║
 * ║    platform/rpi/lifi_hal_rpi.c                           ║
 * ║    platform/x86/lifi_hal_x86.c          (PC simulation)  ║
 * ╚══════════════════════════════════════════════════════════╝
 *
 * To port to a new MCU: implement these ~12 functions. Done.
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#ifndef LIFI_HAL_H
#define LIFI_HAL_H

#include <stdint.h>

/* ════════════════════════════════════════════════════════════════════════════
 * COMMON
 * ════════════════════════════════════════════════════════════════════════════ */

/**
 * @brief  Platform init — called once at startup before everything else.
 *         Set up clocks, power, any platform-global init here.
 */
void LIFI_HAL_Init(void);

/**
 * @brief  Returns milliseconds since boot (monotonic, wraps at ~49 days).
 */
uint32_t LIFI_HAL_GetTickMs(void);

/**
 * @brief  Blocking delay in milliseconds.
 */
void LIFI_HAL_DelayMs(uint32_t ms);

/* ════════════════════════════════════════════════════════════════════════════
 * UART / DEBUG OUTPUT
 * ════════════════════════════════════════════════════════════════════════════ */

/**
 * @brief  Initialize UART at given baud rate for debug/message output.
 */
void LIFI_HAL_UART_Init(uint32_t baud);

/**
 * @brief  Transmit a null-terminated string (blocking, short strings).
 */
void LIFI_HAL_UART_Print(const char *str);

/**
 * @brief  Read one byte from UART input (non-blocking).
 * @param  byte  [out] Received byte if available.
 * @return 1 if a byte was available, 0 if not.
 */
uint8_t LIFI_HAL_UART_ReadByte(uint8_t *byte);

/* ════════════════════════════════════════════════════════════════════════════
 * TX — BIT-CLOCK TIMER + LED/LASER GPIO
 * ════════════════════════════════════════════════════════════════════════════ */

/**
 * @brief  Initialize TX hardware: configure GPIO output + bit-clock timer.
 *         Timer fires at exactly 'bitrate' times per second.
 *         GPIO drives the LED/laser (active HIGH = light ON).
 * @param  bitrate  Symbols per second (e.g., 400, 1000, 10000).
 */
void LIFI_HAL_TX_Init(uint32_t bitrate);

/**
 * @brief  Set the LED/laser output level.
 * @param  bit  1 = LED ON, 0 = LED OFF
 */
void LIFI_HAL_TX_SetSymbol(uint8_t bit);

/**
 * @brief  Start the bit-clock timer (begins firing at bitrate Hz).
 */
void LIFI_HAL_TX_EnableClock(void);

/**
 * @brief  Stop the bit-clock timer and turn off LED.
 */
void LIFI_HAL_TX_DisableClock(void);

/**
 * @brief  Returns 1 if the bit-clock fired since last call (auto-clears).
 *         Call this in the main loop — do NOT do this inside an ISR.
 */
uint8_t LIFI_HAL_TX_ClockFired(void);

/* ════════════════════════════════════════════════════════════════════════════
 * RX — ADC / PHOTODIODE SAMPLER
 * ════════════════════════════════════════════════════════════════════════════ */

/** Number of samples returned per LIFI_HAL_RX_GetSamples() call.
 *  Define this consistently across all platform files. */
#define LIFI_HAL_RX_BLOCK_SIZE   64u

/**
 * @brief  Initialize RX hardware: configure ADC input + DMA.
 * @param  sampleRate  Target samples per second (e.g., 12800, 44100).
 */
void LIFI_HAL_RX_Init(uint32_t sampleRate);

/**
 * @brief  Start continuous ADC acquisition.
 */
void LIFI_HAL_RX_Start(void);

/**
 * @brief  Stop ADC acquisition.
 */
void LIFI_HAL_RX_Stop(void);

/**
 * @brief  Get a block of ADC samples (non-blocking).
 *
 * @param  buf  Output buffer — must hold LIFI_HAL_RX_BLOCK_SIZE uint16_t values.
 *              Values are 12-bit ADC counts (0–4095) or equivalent normalized
 *              to that range by the platform driver.
 * @return 1 if new samples are available and written to buf, 0 if not yet ready.
 */
uint8_t LIFI_HAL_RX_GetSamples(uint16_t *buf);

#endif /* LIFI_HAL_H */
