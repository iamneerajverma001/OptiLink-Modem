/**
 * @file    rx_demod.c
 * @brief   OptiLink v4 RX — Demodulator + decode chain implementation.
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#include "rx_demod.h"
#include "lifi_fec.h"
#include "lifi_interleave.h"
#include <string.h>

void RX_Demod_Init(RX_DEMOD_CTX *ctx, const LIFI_CONFIG_V4 *cfg)
{
    if (ctx == 0 || cfg == 0) return;
    memset(ctx, 0, sizeof(*ctx));

    LiFi_LineCodec_Init(&ctx->lineCtx, cfg->encoding);
    LiFi_Mod_Init(&ctx->modCtx, cfg->modulation,
                   cfg->dimmingRatio, cfg->samplesPerBit);

    ctx->fec               = cfg->fec;
    ctx->interleaveEnabled = cfg->interleaveEnabled;
    ctx->interleaveRows    = cfg->interleaveRows;
    ctx->interleaveCols    = cfg->interleaveCols;
}

void RX_Demod_Reconfigure(RX_DEMOD_CTX *ctx, uint8_t mod, uint8_t enc,
                            uint8_t fec, uint8_t interleaveEnabled)
{
    if (ctx == 0) return;
    LiFi_LineCodec_Init(&ctx->lineCtx, enc);
    LiFi_Mod_Init(&ctx->modCtx, mod, ctx->modCtx.dimmingRatio,
                   ctx->modCtx.samplesPerBit);
    ctx->fec               = fec;
    ctx->interleaveEnabled = interleaveEnabled;
}

void RX_Demod_AccumulateBit(RX_DEMOD_CTX *ctx, uint8_t bit)
{
    if (ctx == 0) return;
    if (ctx->bitCount < RX_DEMOD_MAX_BITS) {
        ctx->bitBuf[ctx->bitCount++] = bit & 1u;
    }
}

void RX_Demod_Reset(RX_DEMOD_CTX *ctx)
{
    if (ctx == 0) return;
    ctx->bitCount = 0;
}

uint16_t RX_Demod_Flush(RX_DEMOD_CTX *ctx, uint8_t *dataOut, uint16_t maxBytes,
                          uint16_t *corrections)
{
    if (ctx == 0 || dataOut == 0 || ctx->bitCount == 0) return 0;
    if (corrections) *corrections = 0;

    /* ── Stage 1: Demodulate symbols → raw bits ── */
    static uint8_t demodBits[RX_DEMOD_MAX_BITS];
    uint16_t demodBitCount = LiFi_Mod_Demodulate(&ctx->modCtx,
                                                   ctx->bitBuf, ctx->bitCount,
                                                   demodBits, RX_DEMOD_MAX_BITS);
    if (demodBitCount == 0) demodBitCount = ctx->bitCount,
        memcpy(demodBits, ctx->bitBuf, ctx->bitCount);

    /* ── Stage 2: Line decode (bits → bytes) ── */
    static uint8_t symbolBytes[RX_DEMOD_MAX_BITS / 8];
    /* maxBytes must be rounded up to hold partial bytes (e.g. Hamming) */
    uint16_t maxSymBytes = (demodBitCount + 7) / 8; 
    
    /* lineCodec Decode returns bytes, write them into symbolBytes */
    uint16_t lineBytes = LiFi_LineCodec_Decode(&ctx->lineCtx,
                                                demodBits, demodBitCount,
                                                symbolBytes, maxSymBytes);

    /* Re-expand decoded bytes to bit array for de-interleave */
    static uint8_t expandedBits[RX_DEMOD_MAX_BITS];
    uint16_t expandedBitCount = 0;
    for (uint16_t i = 0; i < lineBytes && expandedBitCount < RX_DEMOD_MAX_BITS; i++) {
        for (int b = 7; b >= 0; b--) {
            expandedBits[expandedBitCount++] = (symbolBytes[i] >> b) & 1u;
        }
    }

    /* ── Stage 4: De-interleave ── */
    static uint8_t deileaveBits[RX_DEMOD_MAX_BITS];
    const uint8_t *fecIn = expandedBits;
    uint16_t fecBitCount = expandedBitCount;

    if (ctx->interleaveEnabled) {
        uint16_t dilen = LiFi_Deinterleave(expandedBits, expandedBitCount,
                                            ctx->interleaveRows, ctx->interleaveCols,
                                            deileaveBits);
        fecIn       = deileaveBits;
        fecBitCount = dilen;
    }

    /* ── Stage 5: FEC decode ── */
    uint16_t corr = 0;
    uint16_t decoded = LiFi_FEC_Decode(ctx->fec, fecIn, fecBitCount,
                                        (uint8_t*)dataOut, maxBytes, &corr);
    if (corrections) *corrections = corr;

    ctx->bitCount = 0;   /* Auto-reset */

    /* Output from FEC is bits — pack to bytes */
    static uint8_t fecOutBytes[RX_DEMOD_MAX_BYTES];
    uint16_t outByteCount = 0;
    for (uint16_t i = 0; i < decoded && outByteCount < maxBytes; i += 8) {
        uint8_t b = 0;
        for (int bit = 0; bit < 8; bit++) {
            if (i + bit < decoded) {
                b = (b << 1) | (dataOut[i + bit] & 1u);
            } else {
                b = (b << 1);
            }
        }
        fecOutBytes[outByteCount++] = b;
    }
    memcpy(dataOut, fecOutBytes, outByteCount);
    return outByteCount;

    return decoded;
}
