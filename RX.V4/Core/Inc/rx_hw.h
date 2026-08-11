/**
 * @file    rx_hw.h
 * @brief   OptiLink v4 RX — Hardware abstraction (ADC + DMA).
 *
 * Critical design rule: the DMA completion callback sets a flag ONLY.
 * No DSP, no filtering, no state machine logic in the ISR.
 *
 * Hardware:
 *   - ADC1 on PA0 (photodiode input)
 *   - DMA2 Stream0 for circular DMA into double-buffer
 *   - Sample rate configured by ADC clock + prescaler
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#ifndef RX_HW_H
#define RX_HW_H

#include <stdint.h>

#define RX_DMA_BUF_HALF     64u    /**< Half-buffer size in samples          */
#define RX_DMA_BUF_SIZE     (RX_DMA_BUF_HALF * 2u) /**< Full DMA buffer     */

/**
 * @brief  Initialize ADC1 + DMA2 for continuous circular acquisition.
 * @param  adcRate  Desired sample rate (Hz). Actual rate may differ slightly.
 */
void RX_HW_Init(uint32_t adcRate);

/**
 * @brief  Start ADC + DMA acquisition.
 */
void RX_HW_Start(void);

/**
 * @brief  Stop ADC + DMA acquisition.
 */
void RX_HW_Stop(void);

/**
 * @brief  Returns 1 and fills pBuf with RX_DMA_BUF_HALF samples
 *         if a new half-buffer is ready. Clears the flag after reading.
 * @param  pBuf  Output buffer (caller provides, RX_DMA_BUF_HALF uint16_t).
 * @return 1 = new data, 0 = no new data yet.
 */
uint8_t RX_HW_GetSamples(uint16_t *pBuf);

/**
 * @brief  Called from DMA half-complete and full-complete HAL callbacks.
 *         Sets internal flag and copies the ready half into a staging buffer.
 *         !! ISR context — must return in < 2 μs !!
 */
void RX_HW_DMA_HalfComplete_Callback(void);
void RX_HW_DMA_FullComplete_Callback(void);

/**
 * @brief  Returns the measured ADC sample rate (Hz) after calibration.
 */
uint32_t RX_HW_GetActualRate(void);

#endif /* RX_HW_H */
