/**
 * @file    rx_sync.c
 * @brief   OptiLink v4 RX — Sync word detection implementation.
 *
 * Normalized correlator: counts matching bits between received and expected.
 *   ρ = (matches/N) × 2 - 1, where N = 32 bit sync word length.
 *
 * SNR proof: the correlator output SNR is N × (input SNR).
 *   For N=32: SNR gain = 10·log10(32) = 15.05 dB over single-bit detection.
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#include "rx_sync.h"
#include <string.h>

void RX_Sync_Init(RX_SYNC_CTX *ctx, uint32_t syncWord,
                   float corrThreshold, uint8_t useCorrelator)
{
    if (ctx == 0) return;
    memset(ctx, 0, sizeof(*ctx));
    ctx->syncWord       = syncWord;
    ctx->corrThreshold  = corrThreshold;
    ctx->useCorrelator  = useCorrelator;
    ctx->locked         = 0;
}

void RX_Sync_Reset(RX_SYNC_CTX *ctx)
{
    if (ctx == 0) return;
    ctx->shiftReg   = 0;
    ctx->locked     = 0;
    ctx->bitsScanned = 0;
}

/* ══════════════════════════════════════════════════════════════════════════
 * Normalized cross-correlation
 *
 * ρ = (2 × popcount(~(received XOR expected)) - N) / N
 *   where ~XOR counts matching bits.
 * ══════════════════════════════════════════════════════════════════════════ */
float RX_Sync_Correlate(uint32_t received, uint32_t syncWord)
{
    uint32_t match = ~(received ^ syncWord);  /* 1 where bits match */
    /* Count set bits in 'match' (popcount32) */
    uint32_t v = match;
    v = v - ((v >> 1) & 0x55555555u);
    v = (v & 0x33333333u) + ((v >> 2) & 0x33333333u);
    v = (v + (v >> 4)) & 0x0F0F0F0Fu;
    uint32_t popcount = (v * 0x01010101u) >> 24;

    /* Normalize to [-1, +1] */
    return ((float)popcount / 32.0f) * 2.0f - 1.0f;
}

/* ══════════════════════════════════════════════════════════════════════════
 * Bit-by-bit sync detection
 * ══════════════════════════════════════════════════════════════════════════ */
uint8_t RX_Sync_Feed(RX_SYNC_CTX *ctx, uint8_t bit)
{
    if (ctx == 0) return 0;

    /* Shift new bit into MSB of shift register */
    ctx->shiftReg = (ctx->shiftReg << 1) | (bit & 1u);
    ctx->bitsScanned++;

    uint8_t detected = 0;

    if (ctx->useCorrelator) {
        /* Correlator mode: compute normalized correlation */
        float rho = RX_Sync_Correlate(ctx->shiftReg, ctx->syncWord);
        if (rho >= ctx->corrThreshold) {
            detected = 1;
        }
        /* Also check inverted (handles RX polarity inversion) */
        if (!detected) {
            float rhoInv = RX_Sync_Correlate(ctx->shiftReg, ~ctx->syncWord);
            if (rhoInv >= ctx->corrThreshold) {
                detected = 1;
            }
        }
    } else {
        /* Exact-match mode (shift-register comparison, v3-compatible) */
        if (ctx->shiftReg == ctx->syncWord ||
            ctx->shiftReg == ~ctx->syncWord)
        {
            detected = 1;
        }
    }

    if (detected) {
        ctx->locked = 1;
        ctx->syncCount++;
    }

    return detected;
}
