/**
 * @file    lifi_hal_rpi.c
 * @brief   OptiLink HAL — Raspberry Pi (Linux / WiringPi) implementation
 *
 * Hardware mapping:
 *   TX LED/laser → GPIO 18 (BCM pin, PWM-capable)
 *   RX photodiode → via MCP3208 SPI ADC (GPIO SPI0)
 *                   OR /dev/input for a USB photodiode receiver
 *   Bit-clock → POSIX timer (timer_create CLOCK_MONOTONIC)
 *   Debug UART → stdout / printf
 *
 * ↓↓↓  ONLY EDIT THIS BLOCK TO RETARGET  ↓↓↓
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#include "lifi_hal.h"

#ifdef LIFI_PLATFORM_RPI

#include <wiringPi.h>
#include <wiringPiSPI.h>
#include <stdio.h>
#include <string.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>
#include <termios.h>
#include <fcntl.h>

/* ══════════════════════════════════════════════════
 * ↓↓↓  RETARGET BLOCK  ↓↓↓
 * ══════════════════════════════════════════════════ */
#define TX_GPIO_BCM         18      /* BCM GPIO for LED */
#define SPI_CHANNEL         0       /* SPI CE0 for MCP3208 */
#define SPI_SPEED_HZ        1000000 /* 1 MHz SPI */
#define MCP3208_ADC_CH      0       /* MCP3208 channel 0 */
/* ↑↑↑  END RETARGET  ↑↑↑ */

static volatile int  s_clockFlag = 0;
static timer_t       s_timerId;

/* ── POSIX signal handler (bit-clock) ──────────── */
static void timer_handler(int sig, siginfo_t *si, void *uc)
{
    (void)sig; (void)si; (void)uc;
    s_clockFlag = 1;
}

/* MCP3208 SPI ADC read (12-bit) */
static uint16_t mcp3208_read(uint8_t channel)
{
    uint8_t buf[3];
    buf[0] = 0x06 | ((channel & 0x04) >> 2);
    buf[1] = (channel & 0x03) << 6;
    buf[2] = 0x00;
    wiringPiSPIDataRW(SPI_CHANNEL, buf, 3);
    return (uint16_t)(((buf[1] & 0x0F) << 8) | buf[2]);
}

/* ════════ COMMON ════════ */
void LIFI_HAL_Init(void)
{
    wiringPiSetupGpio();  /* BCM numbering */
    wiringPiSPISetup(SPI_CHANNEL, SPI_SPEED_HZ);
}

uint32_t LIFI_HAL_GetTickMs(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)(ts.tv_sec * 1000 + ts.tv_nsec / 1000000);
}

void LIFI_HAL_DelayMs(uint32_t ms) { usleep(ms * 1000); }

/* ════════ UART (stdout) ════════ */
void LIFI_HAL_UART_Init(uint32_t baud) { (void)baud; /* stdout, no init */ }
void LIFI_HAL_UART_Print(const char *str) { if (str) fputs(str, stdout); fflush(stdout); }
uint8_t LIFI_HAL_UART_ReadByte(uint8_t *byte)
{
    int c = fgetc(stdin);
    if (c == EOF) return 0u;
    *byte = (uint8_t)c;
    return 1u;
}

/* ════════ TX ════════ */
void LIFI_HAL_TX_Init(uint32_t bitrate)
{
    pinMode(TX_GPIO_BCM, OUTPUT);
    digitalWrite(TX_GPIO_BCM, LOW);

    /* POSIX interval timer */
    struct sigaction sa = {0};
    sa.sa_flags     = SA_SIGINFO;
    sa.sa_sigaction = timer_handler;
    sigaction(SIGRTMIN, &sa, NULL);

    struct sigevent sev = {0};
    sev.sigev_notify          = SIGEV_SIGNAL;
    sev.sigev_signo           = SIGRTMIN;
    sev.sigev_value.sival_ptr = &s_timerId;
    timer_create(CLOCK_MONOTONIC, &sev, &s_timerId);

    (void)bitrate; /* set in EnableClock */
}

static uint32_t s_bitrate = 400;
void LIFI_HAL_TX_SetSymbol(uint8_t bit) { digitalWrite(TX_GPIO_BCM, bit ? HIGH : LOW); }

void LIFI_HAL_TX_EnableClock(void)
{
    long period_ns = 1000000000L / (long)s_bitrate;
    struct itimerspec its;
    its.it_value.tv_sec     = 0;
    its.it_value.tv_nsec    = period_ns;
    its.it_interval.tv_sec  = 0;
    its.it_interval.tv_nsec = period_ns;
    timer_settime(s_timerId, 0, &its, NULL);
}

void LIFI_HAL_TX_DisableClock(void)
{
    struct itimerspec its = {0};
    timer_settime(s_timerId, 0, &its, NULL);
    LIFI_HAL_TX_SetSymbol(0);
}

uint8_t LIFI_HAL_TX_ClockFired(void)
{
    if (s_clockFlag) { s_clockFlag = 0; return 1u; }
    return 0u;
}

/* ════════ RX ════════ */
void LIFI_HAL_RX_Init(uint32_t sampleRate) { (void)sampleRate; }
void LIFI_HAL_RX_Start(void) {}
void LIFI_HAL_RX_Stop(void)  {}

uint8_t LIFI_HAL_RX_GetSamples(uint16_t *buf)
{
    for (uint16_t i = 0; i < LIFI_HAL_RX_BLOCK_SIZE; i++) {
        buf[i] = mcp3208_read(MCP3208_ADC_CH);
    }
    return 1u;
}

#endif /* LIFI_PLATFORM_RPI */
