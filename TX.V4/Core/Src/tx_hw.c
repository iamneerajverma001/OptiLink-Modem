/**
 * @file    tx_hw.c
 * @brief   OptiLink v4 TX — Hardware bridge (platform-agnostic).
 *
 * This file calls ONLY lifi_hal.h functions.
 * No STM32, ESP32, or RPi includes here.
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#include "tx_hw.h"
#include "lifi_hal.h"

void TX_HW_Init(uint32_t bitrate)
{
    LIFI_HAL_TX_Init(bitrate);
}

void TX_HW_SetSymbol(uint8_t bit)
{
    LIFI_HAL_TX_SetSymbol(bit);
}

uint8_t TX_HW_BitClockFired(void)
{
    return LIFI_HAL_TX_ClockFired();
}

void TX_HW_BitClockISR_Callback(void)
{
    /* Not called directly — the platform HAL owns the ISR.
     * Kept for backward compatibility with any old call sites. */
}

void TX_HW_EnableClock(void)  { LIFI_HAL_TX_EnableClock();  }
void TX_HW_DisableClock(void) { LIFI_HAL_TX_DisableClock(); }
