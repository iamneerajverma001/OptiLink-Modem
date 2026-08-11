/**
 * @file    rx_dpll.h
 * @brief   OptiLink v4 RX — Gardner TED + PI loop filter DPLL.
 *
 * Implements the industry-standard Gardner Timing Error Detector with
 * a Proportional-Integral loop filter for symbol timing recovery.
 *
 * Mathematical basis (from architecture plan §3.5):
 *   Gardner TED:  e[k] = x_mid[k] · (x[k] - x[k-1])
 *   PI filter:    w[k] = w[k-1] + Ki·e[k]
 *                 v[k] = Kp·e[k] + w[k]
 *   NCO update:   μ[k+1] = μ[k] - v[k]   (μ = fractional sample offset)
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#ifndef RX_DPLL_H
#define RX_DPLL_H

#include <stdint.h>

/**
 * @brief  DPLL state context.
 */
typedef struct {
    float  Kp;              /**< PI proportional gain (from ωn, ζ, Kd)     */
    float  Ki;              /**< PI integral gain                            */

    float  integratorState; /**< PI integrator accumulator w[k]             */
    float  mu;              /**< NCO fractional sample offset μ ∈ [0, 1)   */

    float  xPrev;           /**< x[k-1]: previous on-time sample            */
    float  xMid;            /**< Midpoint sample between symbols            */
    float  xCurr;           /**< x[k]: current on-time sample               */

    float  phaseError;      /**< Most recent TED error e[k]                 */
    float  phaseErrorFilt;  /**< Filtered phase error (loop filter output)  */

    float  lockThresh;      /**< |e| < this → increment lock counter        */
    float  unlockThresh;    /**< |e| > this → reset lock counter            */
    uint16_t lockCounter;   /**< Number of consecutive in-lock steps        */
    uint8_t  locked;        /**< 1 = timing lock achieved                   */

    uint16_t samplesPerBit; /**< Oversampling factor (samples per symbol)   */
    uint16_t sampleCount;   /**< Sample counter within current symbol       */
    float    eyeOffset;     /**< Optimal sampling point (samples into bit)  */
} RX_DPLL_CTX;

/**
 * @brief  Initialize the DPLL.
 * @param  Kp, Ki          PI gains (from LiFi_Config_V4_ComputeDPLLGains).
 * @param  samplesPerBit   Oversampling factor.
 * @param  eyeOffset       Ideal sample position within a bit period.
 * @param  lockThresh      Phase error |e| < this to claim lock.
 * @param  unlockThresh    Phase error |e| > this to declare lost.
 */
void RX_DPLL_Init(RX_DPLL_CTX *ctx,
                   float Kp, float Ki,
                   uint16_t samplesPerBit, float eyeOffset,
                   float lockThresh, float unlockThresh);

/**
 * @brief  Reset DPLL state (call after sync detection).
 */
void RX_DPLL_Reset(RX_DPLL_CTX *ctx);

/**
 * @brief  Feed one processed sample into the DPLL.
 *
 * @param  ctx      DPLL context.
 * @param  sample   Processed (AGC-normalized) sample.
 * @param  bitOut   [out] Set to the decided bit value at the optimal sample point.
 * @param  bitReady [out] Set to 1 when a complete symbol has been processed.
 */
void RX_DPLL_Feed(RX_DPLL_CTX *ctx, float sample,
                   uint8_t *bitOut, uint8_t *bitReady);

/**
 * @brief  Returns 1 if timing lock is established.
 */
uint8_t RX_DPLL_IsLocked(const RX_DPLL_CTX *ctx);

/**
 * @brief  Get current phase error (for telemetry).
 */
float RX_DPLL_GetPhaseError(const RX_DPLL_CTX *ctx);

#endif /* RX_DPLL_H */
