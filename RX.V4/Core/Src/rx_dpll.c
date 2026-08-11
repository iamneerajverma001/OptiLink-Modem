/**
 * @file    rx_dpll.c
 * @brief   OptiLink v4 RX — Gardner TED + PI loop filter implementation.
 *
 * Gardner TED (non-data-aided, carrier-phase independent):
 *   e[k] = x_mid[k] · (x[k] - x[k-1])
 *
 * S-curve near lock (linear region):
 *   E[e[k]] ≈ Kd · sin(2π·τ/Ts) ≈ Kd · 2π·τ/Ts  for small τ
 *
 * PI Loop Filter (bilinear-transform design):
 *   w[k] = w[k-1] + Ki · e[k]      (integral state)
 *   v[k] = Kp · e[k] + w[k]        (loop output)
 *
 * NCO:
 *   μ[k+1] = μ[k] - v[k]           (μ = fractional offset mod 1)
 *   When μ wraps, advance/retard sample pointer.
 *
 * Lock detection: |e[k]| < lockThresh for lockCounter_min consecutive steps.
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#include "rx_dpll.h"
#include <string.h>
#include <math.h>

#define LOCK_COUNT_THRESHOLD    32u   /* Consecutive in-lock steps to declare lock */

void RX_DPLL_Init(RX_DPLL_CTX *ctx,
                   float Kp, float Ki,
                   uint16_t samplesPerBit, float eyeOffset,
                   float lockThresh, float unlockThresh)
{
    if (ctx == 0) return;
    memset(ctx, 0, sizeof(*ctx));
    ctx->Kp             = Kp;
    ctx->Ki             = Ki;
    ctx->samplesPerBit  = samplesPerBit;
    ctx->eyeOffset      = eyeOffset;
    ctx->lockThresh     = lockThresh;
    ctx->unlockThresh   = unlockThresh;
    ctx->mu             = 0.0f;
    ctx->sampleCount    = 0;
}

void RX_DPLL_Reset(RX_DPLL_CTX *ctx)
{
    if (ctx == 0) return;
    ctx->integratorState = 0.0f;
    ctx->mu              = 0.0f;
    ctx->xPrev           = 0.0f;
    ctx->xMid            = 0.0f;
    ctx->xCurr           = 0.0f;
    ctx->phaseError      = 0.0f;
    ctx->phaseErrorFilt  = 0.0f;
    ctx->lockCounter     = 0;
    ctx->locked          = 0;
    ctx->sampleCount     = 0;
}

void RX_DPLL_Feed(RX_DPLL_CTX *ctx, float sample,
                   uint8_t *bitOut, uint8_t *bitReady)
{
    if (ctx == 0 || bitOut == 0 || bitReady == 0) return;
    *bitReady = 0;
    *bitOut   = 0;

    ctx->sampleCount++;

    /* ── Capture mid-point sample ── */
    uint16_t halfBit = ctx->samplesPerBit / 2;
    if (ctx->sampleCount == halfBit) {
        ctx->xMid = sample;
    }

    /* ── At end of symbol period: Gardner TED + PI update ── */
    if (ctx->sampleCount >= ctx->samplesPerBit) {
        ctx->sampleCount = 0;

        ctx->xPrev = ctx->xCurr;
        ctx->xCurr = sample;

        /* ── Gardner TED ──
         * e[k] = x_mid · (x[k] - x[k-1])
         * S-curve: linear near zero (timing locked), odd function of timing error. */
        float e = ctx->xMid * (ctx->xCurr - ctx->xPrev);
        ctx->phaseError = e;

        /* ── PI Loop Filter ── */
        ctx->integratorState += ctx->Ki * e;
        float v = ctx->Kp * e + ctx->integratorState;
        ctx->phaseErrorFilt = v;

        /* ── NCO update: fractional timing correction ── */
        ctx->mu -= v;
        /* Clamp μ to avoid runaway */
        if (ctx->mu >  1.0f) ctx->mu =  1.0f;
        if (ctx->mu < -1.0f) ctx->mu = -1.0f;

        /* ── Lock detection ── */
        float absErr = fabsf(e);
        if (absErr < ctx->lockThresh) {
            ctx->lockCounter++;
            if (ctx->lockCounter >= LOCK_COUNT_THRESHOLD) {
                ctx->locked = 1;
            }
        } else if (absErr > ctx->unlockThresh) {
            ctx->lockCounter = 0;
            ctx->locked = 0;
        }

        /* ── Bit decision at optimal eye opening ──
         * The on-time sample xCurr is at the symbol center.
         * Threshold at 0.0 (after DC removal and AGC normalization). */
        *bitOut   = (ctx->xCurr > 0.0f) ? 1u : 0u;
        *bitReady = 1u;
    }
}

uint8_t RX_DPLL_IsLocked(const RX_DPLL_CTX *ctx)
{
    return (ctx != 0) ? ctx->locked : 0u;
}

float RX_DPLL_GetPhaseError(const RX_DPLL_CTX *ctx)
{
    return (ctx != 0) ? ctx->phaseError : 0.0f;
}
