/**
 * @file    tx_hw.h
 * @brief   OptiLink v4 TX — Hardware abstraction (Timer ISR + GPIO bit-clock).
 *
 * Architecture rule: the ISR does NOTHING except set a flag.
 * All modulation and bit-clock logic runs in tx_controller.c (main loop).
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#ifndef TX_HW_H
#define TX_HW_H

#include <stdint.h>

/**
 * @brief  Initialize the TX bit-clock timer (TIM2 @ bitrate Hz).
 *         Must be called once after HAL_Init().
 */
void TX_HW_Init(uint32_t bitrate);

/**
 * @brief  Output one symbol bit to the laser/LED GPIO (PA5 by default).
 * @param  bit  0 → LED off, 1 → LED on
 */
void TX_HW_SetSymbol(uint8_t bit);

/**
 * @brief  Returns 1 if the bit-clock timer fired since last cleared, else 0.
 *         Automatically clears the flag after reading.
 */
uint8_t TX_HW_BitClockFired(void);

/**
 * @brief  Called from TIM2_IRQHandler — sets the bit-clock flag.
 *         No processing here — ISR must complete in < 1 μs.
 */
void TX_HW_BitClockISR_Callback(void);

/**
 * @brief  Enable / disable the bit-clock timer interrupt.
 */
void TX_HW_EnableClock(void);
void TX_HW_DisableClock(void);

#endif /* TX_HW_H */
