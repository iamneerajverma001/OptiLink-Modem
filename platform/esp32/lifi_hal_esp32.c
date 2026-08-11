/**
 * @file    lifi_hal_esp32.c
 * @brief   OptiLink HAL — ESP32 implementation (ESP-IDF)
 *
 * Hardware mapping:
 *   TX LED/laser → GPIO 2   (configurable below)
 *   RX photodiode → GPIO 34 (ADC1_CH6, input-only pin)
 *   Bit-clock → esp_timer (high-res timer, 1 μs resolution)
 *   Debug UART → UART0 (USB-serial, default)
 *
 * ↓↓↓  ONLY EDIT THIS BLOCK TO RETARGET  ↓↓↓
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#include "lifi_hal.h"

#ifdef LIFI_PLATFORM_ESP32

#include "driver/gpio.h"
#include "driver/adc.h"
#include "esp_timer.h"
#include "driver/uart.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>
#include <stdio.h>

/* ══════════════════════════════════════════════════
 * ↓↓↓  RETARGET BLOCK — edit only these  ↓↓↓
 * ══════════════════════════════════════════════════ */
#define TX_GPIO_PIN         2           /* LED/laser output GPIO */
#define RX_ADC_CHANNEL      ADC1_CHANNEL_6  /* GPIO 34 */
#define RX_ADC_ATTEN        ADC_ATTEN_DB_11 /* 0–3.9V range */
#define UART_PORT           UART_NUM_0
/* ↑↑↑  END RETARGET  ↑↑↑ */

static volatile uint8_t  s_clockFlag = 0;
static esp_timer_handle_t s_timer;

static uint16_t s_sampleBuf[LIFI_HAL_RX_BLOCK_SIZE];
static uint8_t  s_sampleIdx = 0;
static volatile uint8_t s_blockReady = 0;

/* ── Timer ISR ──────────────────────────────────── */
static void timer_isr(void *arg) { (void)arg; s_clockFlag = 1; }

/* ════════ COMMON ════════ */
void LIFI_HAL_Init(void)   { /* ESP-IDF auto-inits on app_main entry */ }
uint32_t LIFI_HAL_GetTickMs(void) { return (uint32_t)(esp_timer_get_time() / 1000); }
void LIFI_HAL_DelayMs(uint32_t ms) { vTaskDelay(pdMS_TO_TICKS(ms)); }

/* ════════ UART ════════ */
void LIFI_HAL_UART_Init(uint32_t baud)
{
    uart_config_t cfg = {
        .baud_rate  = (int)baud,
        .data_bits  = UART_DATA_8_BITS,
        .parity     = UART_PARITY_DISABLE,
        .stop_bits  = UART_STOP_BITS_1,
        .flow_ctrl  = UART_HW_FLOWCTRL_DISABLE,
    };
    uart_param_config(UART_PORT, &cfg);
    uart_driver_install(UART_PORT, 256, 0, 0, NULL, 0);
}

void LIFI_HAL_UART_Print(const char *str)
{
    if (str) uart_write_bytes(UART_PORT, str, strlen(str));
}

uint8_t LIFI_HAL_UART_ReadByte(uint8_t *byte)
{
    return (uart_read_bytes(UART_PORT, byte, 1, 0) == 1) ? 1u : 0u;
}

/* ════════ TX ════════ */
void LIFI_HAL_TX_Init(uint32_t bitrate)
{
    gpio_reset_pin(TX_GPIO_PIN);
    gpio_set_direction(TX_GPIO_PIN, GPIO_MODE_OUTPUT);
    gpio_set_level(TX_GPIO_PIN, 0);

    esp_timer_create_args_t args = {
        .callback = timer_isr,
        .name     = "lifi_tx"
    };
    esp_timer_create(&args, &s_timer);
    (void)bitrate;  /* Period set in EnableClock */
    /* Store bitrate for use in EnableClock */
}

static uint32_t s_bitrate = 400;
void LIFI_HAL_TX_Init(uint32_t bitrate) { s_bitrate = bitrate; /* re-declared above for clarity */ }

void LIFI_HAL_TX_SetSymbol(uint8_t bit) { gpio_set_level(TX_GPIO_PIN, bit ? 1 : 0); }

void LIFI_HAL_TX_EnableClock(void)
{
    uint64_t period_us = 1000000ULL / s_bitrate;
    esp_timer_start_periodic(s_timer, period_us);
}

void LIFI_HAL_TX_DisableClock(void)
{
    esp_timer_stop(s_timer);
    LIFI_HAL_TX_SetSymbol(0);
}

uint8_t LIFI_HAL_TX_ClockFired(void)
{
    if (s_clockFlag) { s_clockFlag = 0; return 1u; }
    return 0u;
}

/* ════════ RX ════════ */
void LIFI_HAL_RX_Init(uint32_t sampleRate)
{
    (void)sampleRate;
    adc1_config_width(ADC_WIDTH_BIT_12);
    adc1_config_channel_atten(RX_ADC_CHANNEL, RX_ADC_ATTEN);
    s_sampleIdx  = 0;
    s_blockReady = 0;
}

void LIFI_HAL_RX_Start(void) { s_sampleIdx = 0; s_blockReady = 0; }
void LIFI_HAL_RX_Stop(void)  { /* nothing to stop for polling ADC */ }

uint8_t LIFI_HAL_RX_GetSamples(uint16_t *buf)
{
    /* Polling mode: fill block synchronously */
    for (uint8_t i = 0; i < LIFI_HAL_RX_BLOCK_SIZE; i++) {
        s_sampleBuf[i] = (uint16_t)adc1_get_raw(RX_ADC_CHANNEL);
    }
    memcpy(buf, s_sampleBuf, LIFI_HAL_RX_BLOCK_SIZE * sizeof(uint16_t));
    return 1u;  /* Always ready (polling) */
}

#endif /* LIFI_PLATFORM_ESP32 */
