/**
 * @file    rx_hw.c
 * @brief   OptiLink v4 RX — Hardware bridge (platform-agnostic).
 *
 * This file calls ONLY lifi_hal.h functions.
 * No STM32, ESP32, or RPi includes here.
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#include "rx_hw.h"
#include "lifi_hal.h"

void RX_HW_Init(uint32_t adcRate)  { LIFI_HAL_RX_Init(adcRate); }
void RX_HW_Start(void)             { LIFI_HAL_RX_Start(); }
void RX_HW_Stop(void)              { LIFI_HAL_RX_Stop();  }

uint8_t RX_HW_GetSamples(uint16_t *pBuf)
{
    return LIFI_HAL_RX_GetSamples(pBuf);
}

/* ISR callbacks — kept for backward compat, platform HAL owns the real ISR */
void RX_HW_DMA_HalfComplete_Callback(void) {}
void RX_HW_DMA_FullComplete_Callback(void) {}

uint32_t RX_HW_GetActualRate(void) { return 12800u; }
