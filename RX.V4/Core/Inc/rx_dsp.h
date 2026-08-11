/**
 * @file    rx_dsp.h
 * @brief   OptiLink v4 RX — DSP front-end: AGC, matched filter, noise estimator.
 *
 * Processing chain applied to every new sample block:
 *   1. DC removal (subtract running mean)
 *   2. AGC (normalize amplitude to A_ref)
 *   3. Envelope estimation (for threshold tracking)
 *   4. Noise floor estimation (during idle periods)
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#ifndef RX_DSP_H
#define RX_DSP_H

#include <stdint.h>

/**
 * @brief  DSP front-end context.
 */
typedef struct {
    float agcGain;          /**< Current AGC gain factor                    */
    float agcStepSize;      /**< μ_AGC: update step size (0.001–0.01)      */
    float agcReference;     /**< A_ref: target output amplitude             */

    float dcLevel;          /**< Running DC level estimate                  */
    float dcAlpha;          /**< EMA coefficient for DC tracking (≈0.999)  */

    float envelope;         /**< Current signal envelope (peak estimate)    */
    float envRise;          /**< Envelope attack rate                       */
    float envFall;          /**< Envelope decay rate                        */

    float noiseFloor;       /**< Estimated noise power (σ²)                */
    float noiseAlpha;       /**< EMA for noise floor (≈0.99)               */

    float snrEstimate;      /**< Current SNR estimate (linear)              */
    float snrDb;            /**< SNR in dB                                  */
} RX_DSP_CTX;

/**
 * @brief  Initialize DSP context with configuration parameters.
 */
void RX_DSP_Init(RX_DSP_CTX *ctx, float agcStepSize, float agcReference,
                  float noiseAlpha, float envRise, float envFall);

/**
 * @brief  Process a block of ADC samples through the DSP front-end.
 *
 * @param  ctx     DSP context (updated in place).
 * @param  rawIn   Raw 12-bit ADC samples.
 * @param  nSamples Number of samples.
 * @param  procOut  Processed float output (normalized, DC-removed).
 *
 * After this call:
 *   - ctx->agcGain is updated
 *   - ctx->envelope is updated
 *   - ctx->noiseFloor is updated
 *   - ctx->snrEstimate is updated
 *   - procOut contains AGC-normalized, DC-removed samples
 */
void RX_DSP_Process(RX_DSP_CTX *ctx,
                     const uint16_t *rawIn, uint16_t nSamples,
                     float *procOut);

/**
 * @brief  Compute adaptive decision threshold from DSP state.
 *
 * Optimal threshold: midpoint between noise floor and signal peak.
 * Returns a value in [0, agcReference].
 */
float RX_DSP_GetThreshold(const RX_DSP_CTX *ctx);

/**
 * @brief  Returns 1 if the current SNR is above minimum usable (≈3 dB).
 */
uint8_t RX_DSP_SignalPresent(const RX_DSP_CTX *ctx);

#endif /* RX_DSP_H */
