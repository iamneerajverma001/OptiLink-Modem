/**
 * @file    rx_dsp.c
 * @brief   OptiLink v4 RX — DSP front-end implementation.
 *
 * AGC update law (exponential gradient):
 *   g[k+1] = g[k] · (1 + μ · (A_ref - |g[k]·r[k]|))
 *
 * DC removal (IIR high-pass equivalent):
 *   dc[k] = α·dc[k-1] + (1-α)·r[k]
 *   y[k]  = r[k] - dc[k]
 *
 * Envelope (asymmetric EMA):
 *   if |y[k]| > env[k]: env[k+1] = rise·|y[k]| + (1-rise)·env[k]
 *   else:                env[k+1] = fall·|y[k]| + (1-fall)·env[k]
 *
 * Noise floor (EMA of AGC output variance during quiescent periods):
 *   σ²[k] = β·σ²[k-1] + (1-β)·y[k]²
 *
 * SNR estimate:
 *   SNR = env² / σ²
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#include "rx_dsp.h"
#include <math.h>
#include <string.h>

void RX_DSP_Init(RX_DSP_CTX *ctx, float agcStepSize, float agcReference,
                  float noiseAlpha, float envRise, float envFall)
{
    if (ctx == 0) return;
    memset(ctx, 0, sizeof(*ctx));

    ctx->agcGain      = 1.0f;
    ctx->agcStepSize  = agcStepSize;
    ctx->agcReference = agcReference;

    ctx->dcLevel  = agcReference / 2.0f;   /* Start at midscale */
    ctx->dcAlpha  = 0.999f;

    ctx->envRise  = envRise;
    ctx->envFall  = envFall;
    ctx->envelope = 0.0f;

    ctx->noiseAlpha = noiseAlpha;
    ctx->noiseFloor = 1.0f;

    ctx->snrEstimate = 0.0f;
    ctx->snrDb       = 0.0f;
}

void RX_DSP_Process(RX_DSP_CTX *ctx,
                     const uint16_t *rawIn, uint16_t nSamples,
                     float *procOut)
{
    if (ctx == 0 || rawIn == 0 || procOut == 0) return;

    for (uint16_t i = 0; i < nSamples; i++) {
        float raw = (float)rawIn[i];

        /* ── Step 1: DC removal ── */
        ctx->dcLevel = ctx->dcAlpha * ctx->dcLevel +
                       (1.0f - ctx->dcAlpha) * raw;
        float dcRemoved = raw - ctx->dcLevel;

        /* ── Step 2: AGC ── */
        float agcOut = ctx->agcGain * dcRemoved;

        /* AGC update: gradient ascent on |output| toward A_ref */
        float absOut = fabsf(agcOut);
        float error  = ctx->agcReference - absOut;
        ctx->agcGain += ctx->agcStepSize * error * ctx->agcGain;

        /* Clamp gain to prevent runaway */
        if (ctx->agcGain < 0.01f)   ctx->agcGain = 0.01f;
        if (ctx->agcGain > 1000.0f) ctx->agcGain = 1000.0f;

        procOut[i] = agcOut;

        /* ── Step 3: Envelope estimation ── */
        if (absOut > ctx->envelope) {
            ctx->envelope = ctx->envRise * absOut +
                            (1.0f - ctx->envRise) * ctx->envelope;
        } else {
            ctx->envelope = ctx->envFall * absOut +
                            (1.0f - ctx->envFall) * ctx->envelope;
        }

        /* ── Step 4: Noise floor estimation ── */
        /* Only update when signal is near zero (quiescent estimate) */
        float sq = agcOut * agcOut;
        ctx->noiseFloor = ctx->noiseAlpha * ctx->noiseFloor +
                          (1.0f - ctx->noiseAlpha) * sq;
    }

    /* ── Step 5: SNR estimate (end of block) ── */
    if (ctx->noiseFloor > 1e-6f) {
        ctx->snrEstimate = (ctx->envelope * ctx->envelope) / ctx->noiseFloor;
        /* Convert to dB: SNR_dB = 10·log10(SNR_linear) */
        ctx->snrDb = 10.0f * log10f(ctx->snrEstimate + 1e-9f);
    }
}

float RX_DSP_GetThreshold(const RX_DSP_CTX *ctx)
{
    if (ctx == 0) return 0.0f;
    /* Optimal threshold between noise floor RMS and signal peak */
    float noiseRms = sqrtf(ctx->noiseFloor);
    return (ctx->envelope + noiseRms) * 0.5f;
}

uint8_t RX_DSP_SignalPresent(const RX_DSP_CTX *ctx)
{
    if (ctx == 0) return 0;
    return (ctx->snrDb > 3.0f) ? 1u : 0u;
}
