/**
 * @file    lifi_hal_x86.c
 * @brief   OptiLink HAL — x86/x64 PC simulation (Windows & Linux)
 *
 * No hardware required. Runs the full LiFi stack on a PC:
 *   TX "LED" → writes bits to a continuous optical state
 *   RX "ADC" → samples from the continuous state
 *   Bit-clock → clock_gettime
 *   UART → stdout
 *
 * Perfect for unit-testing encoders, FEC, and framing WITHOUT hardware.
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#include "lifi_hal.h"

#ifdef LIFI_PLATFORM_X86

#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <time.h>

#ifdef _WIN32
  #include <windows.h>
  #include <conio.h>
  static uint32_t get_ms(void) { return (uint32_t)GetTickCount(); }
  static void sleep_ms(uint32_t ms) { Sleep(ms); }
#else
  #include <unistd.h>
  static uint32_t get_ms(void) {
      struct timespec ts;
      clock_gettime(CLOCK_MONOTONIC, &ts);
      return (uint32_t)(ts.tv_sec * 1000 + ts.tv_nsec / 1000000);
  }
  static void sleep_ms(uint32_t ms) { usleep(ms * 1000); }
#endif

/* ── Simulated TX→RX continuous optical state ──── */
uint8_t s_opticalState = 0;

/* ── Clock simulation ───────────────────────────── */
static uint32_t s_bitrate    = 400;
static uint32_t s_lastTickMs = 0;
static uint8_t  s_clockFlag  = 0;

/* ADC simulation */
static uint16_t s_adcBuf[LIFI_HAL_RX_BLOCK_SIZE];

/* ════════ COMMON ════════ */
void LIFI_HAL_Init(void) {}
uint32_t LIFI_HAL_GetTickMs(void) { return get_ms(); }
void LIFI_HAL_DelayMs(uint32_t ms) { sleep_ms(ms); }

/* ════════ UART (stdout) ════════ */
void LIFI_HAL_UART_Init(uint32_t baud) { (void)baud; }
void LIFI_HAL_UART_Print(const char *str) { if (str) { fputs(str, stdout); fflush(stdout); } }
uint8_t LIFI_HAL_UART_ReadByte(uint8_t *byte)
{
    /* Non-blocking stdin read */
#ifdef _WIN32
    if (_kbhit()) { *byte = (uint8_t)_getch(); return 1u; }
#else
    int flags = fcntl(0, F_GETFL, 0);
    fcntl(0, F_SETFL, flags | O_NONBLOCK);
    int c = getchar();
    fcntl(0, F_SETFL, flags);
    if (c != EOF) { *byte = (uint8_t)c; return 1u; }
#endif
    return 0u;
}

/* ════════ TX ════════ */
void LIFI_HAL_TX_Init(uint32_t bitrate) { s_bitrate = bitrate; s_lastTickMs = get_ms(); }

void LIFI_HAL_TX_SetSymbol(uint8_t bit)
{
    /* Set the continuous optical state for the ADC to sample */
    s_opticalState = bit;
}

void LIFI_HAL_TX_EnableClock(void)  { s_lastTickMs = get_ms(); s_clockFlag = 0; }
void LIFI_HAL_TX_DisableClock(void) { LIFI_HAL_TX_SetSymbol(0); }

uint8_t LIFI_HAL_TX_ClockFired(void)
{
    /* Simulate clock by measuring real elapsed time */
    uint32_t now = get_ms();
    uint32_t periodMs = 1000u / s_bitrate;
    if (periodMs == 0) periodMs = 1;
    if (now - s_lastTickMs >= periodMs) {
        s_lastTickMs += periodMs;
        return 1u;
    }
    return 0u;
}

/* ════════ RX ════════ */
void LIFI_HAL_RX_Init(uint32_t sampleRate) { (void)sampleRate; }
void LIFI_HAL_RX_Start(void) {}
void LIFI_HAL_RX_Stop(void)  {}

uint8_t LIFI_HAL_RX_GetSamples(uint16_t *buf)
{
    /* Simulate ADC sampling the current optical state at 12.8 kHz */
    /* Add a bit of random noise (e.g. ±50) to make the DPLL/AGC work realistically */
    for (uint16_t i = 0; i < LIFI_HAL_RX_BLOCK_SIZE; i++) {
        uint16_t base = s_opticalState ? 3000u : 100u;
        
        /* Basic pseudo-random noise generator */
        static uint32_t seed = 12345;
        seed = (1103515245 * seed + 12345);
        int16_t noise = (int16_t)((seed >> 16) % 100) - 50; 
        
        int32_t val = (int32_t)base + noise;
        if (val < 0) val = 0;
        if (val > 4095) val = 4095;
        s_adcBuf[i] = (uint16_t)val;
    }
    memcpy(buf, s_adcBuf, LIFI_HAL_RX_BLOCK_SIZE * sizeof(uint16_t));
    
    /* Simulate the ADC taking real time by delaying slightly */
    /* LIFI_HAL_RX_BLOCK_SIZE (64) at 12800 Hz = 5 ms */
    sleep_ms(5);
    return 1u;
}

#endif /* LIFI_PLATFORM_X86 */
