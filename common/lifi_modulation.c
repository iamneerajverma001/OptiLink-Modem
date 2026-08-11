/**
 * @file    lifi_modulation.c
 * @brief   OptiLink v4 — Modulation/Demodulation implementation.
 *
 * Implements:  OOK, 2-PPM, 4-PPM, VPPM, Manchester-OOK.
 *
 * Mathematical basis for each scheme is documented in the architecture plan
 * (Section 3.1).  Key BER equations:
 *
 *   OOK:            Pe = Q(√(SNR/4))
 *   2-PPM:          Pe = Q(√(SNR/2))
 *   4-PPM:          Pe ≈ (3/2)·Q(√(SNR))
 *   VPPM:           Pe = Q(√(SNR/2)·min(d, 1-d))
 *   Manchester-OOK: Pe = Q(√(SNR/4))  (same as OOK, 3dB BW penalty)
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#include "lifi_modulation.h"

void LiFi_Mod_Init(LIFI_MOD_CTX *ctx, uint8_t scheme,
                    float dimmingRatio, uint16_t samplesPerBit)
{
    if (ctx == 0) return;
    ctx->scheme        = scheme;
    ctx->dimmingRatio  = dimmingRatio;
    ctx->samplesPerBit = samplesPerBit;
}

/* ══════════════════════════════════════════════════════════════════════════
 * Symbol count helpers
 * ══════════════════════════════════════════════════════════════════════════ */

uint16_t LiFi_Mod_GetSymbolCount(uint8_t scheme, uint16_t dataBits)
{
    switch (scheme) {
        case LIFI_MOD_OOK:            return dataBits;          /* 1:1 */
        case LIFI_MOD_2PPM:           return dataBits * 2u;     /* 1 bit → 2 slots */
        case LIFI_MOD_4PPM:           return (dataBits / 2u) * 4u; /* 2 bits → 4 slots */
        case LIFI_MOD_VPPM:           return dataBits * 2u;     /* 1 bit → 2 half-periods */
        case LIFI_MOD_MANCHESTER_OOK: return dataBits * 2u;     /* 1 bit → 2 half-bits */
        default:                      return dataBits;
    }
}

float LiFi_Mod_GetBitsPerSymbol(uint8_t scheme)
{
    switch (scheme) {
        case LIFI_MOD_OOK:            return 1.0f;
        case LIFI_MOD_2PPM:           return 0.5f;   /* 1 bit per 2 slots */
        case LIFI_MOD_4PPM:           return 0.5f;   /* 2 bits per 4 slots */
        case LIFI_MOD_VPPM:           return 0.5f;
        case LIFI_MOD_MANCHESTER_OOK: return 0.5f;
        default:                      return 1.0f;
    }
}

/* ══════════════════════════════════════════════════════════════════════════
 * OOK Modulator: bit → symbol (identity)
 *
 *   s(t) = a_k · p(t - kTb)
 *   '1' → HIGH, '0' → LOW
 * ══════════════════════════════════════════════════════════════════════════ */

static uint16_t mod_ook(const uint8_t *bitsIn, uint16_t numBits,
                         uint8_t *out, uint16_t maxOut)
{
    uint16_t n = (numBits < maxOut) ? numBits : maxOut;
    for (uint16_t i = 0; i < n; i++) {
        out[i] = bitsIn[i] & 1u;
    }
    return n;
}

static uint16_t demod_ook(const uint8_t *symbolsIn, uint16_t numSymbols,
                           uint8_t *bitsOut, uint16_t maxBits)
{
    uint16_t n = (numSymbols < maxBits) ? numSymbols : maxBits;
    for (uint16_t i = 0; i < n; i++) {
        bitsOut[i] = symbolsIn[i] & 1u;
    }
    return n;
}

/* ══════════════════════════════════════════════════════════════════════════
 * 2-PPM Modulator
 *
 *   '0' → [1, 0]  (pulse in first slot)
 *   '1' → [0, 1]  (pulse in second slot)
 *
 *   Receiver: compare energy in each slot, pick higher.
 * ══════════════════════════════════════════════════════════════════════════ */

static uint16_t mod_2ppm(const uint8_t *bitsIn, uint16_t numBits,
                          uint8_t *out, uint16_t maxOut)
{
    uint16_t idx = 0;
    for (uint16_t i = 0; i < numBits && idx + 1 < maxOut; i++) {
        if (bitsIn[i] & 1u) {
            out[idx++] = 0;
            out[idx++] = 1;
        } else {
            out[idx++] = 1;
            out[idx++] = 0;
        }
    }
    return idx;
}

static uint16_t demod_2ppm(const uint8_t *symbolsIn, uint16_t numSymbols,
                            uint8_t *bitsOut, uint16_t maxBits)
{
    uint16_t bitIdx = 0;
    for (uint16_t i = 0; i + 1 < numSymbols && bitIdx < maxBits; i += 2) {
        /* Pulse in second slot → '1', in first slot → '0' */
        bitsOut[bitIdx++] = (symbolsIn[i + 1] > symbolsIn[i]) ? 1u : 0u;
    }
    return bitIdx;
}

/* ══════════════════════════════════════════════════════════════════════════
 * 4-PPM Modulator
 *
 *   2 data bits select one of 4 slots to place the pulse:
 *   "00" → [1,0,0,0], "01" → [0,1,0,0],
 *   "10" → [0,0,1,0], "11" → [0,0,0,1]
 *
 *   Power efficiency: √(4·log2(4)/4) = √2 ≈ 3dB gain over OOK.
 * ══════════════════════════════════════════════════════════════════════════ */

static uint16_t mod_4ppm(const uint8_t *bitsIn, uint16_t numBits,
                          uint8_t *out, uint16_t maxOut)
{
    uint16_t idx = 0;
    for (uint16_t i = 0; i + 1 < numBits && idx + 3 < maxOut; i += 2) {
        uint8_t symbol = ((bitsIn[i] & 1u) << 1) | (bitsIn[i + 1] & 1u);
        /* Clear all 4 slots */
        out[idx]     = 0;
        out[idx + 1] = 0;
        out[idx + 2] = 0;
        out[idx + 3] = 0;
        /* Place pulse in selected slot */
        out[idx + symbol] = 1;
        idx += 4;
    }
    return idx;
}

static uint16_t demod_4ppm(const uint8_t *symbolsIn, uint16_t numSymbols,
                            uint8_t *bitsOut, uint16_t maxBits)
{
    uint16_t bitIdx = 0;
    for (uint16_t i = 0; i + 3 < numSymbols && bitIdx + 1 < maxBits; i += 4) {
        /* Find slot with highest value (max-likelihood detection) */
        uint8_t maxVal = 0;
        uint8_t maxSlot = 0;
        for (uint8_t s = 0; s < 4; s++) {
            if (symbolsIn[i + s] > maxVal) {
                maxVal = symbolsIn[i + s];
                maxSlot = s;
            }
        }
        bitsOut[bitIdx++] = (maxSlot >> 1) & 1u;
        bitsOut[bitIdx++] =  maxSlot       & 1u;
    }
    return bitIdx;
}

/* ══════════════════════════════════════════════════════════════════════════
 * VPPM Modulator (Variable Pulse Position Modulation)
 *
 *   IEEE 802.15.7: pulse width = d·Ts, position encodes data.
 *
 *   '1' → pulse at start:  [1, 1, ..., 1, 0, 0, ..., 0]
 *                           |← d·Ts →||← (1-d)·Ts →|
 *
 *   '0' → pulse at end:    [0, 0, ..., 0, 1, 1, ..., 1]
 *                           |← (1-d)·Ts →||← d·Ts →|
 *
 *   For simplicity at the bit level, we use 2 half-periods:
 *   '1' → [1, 0]   (pulse-first), '0' → [0, 1] (pulse-last).
 *   Dimming ratio affects the duty cycle in the actual PWM output.
 * ══════════════════════════════════════════════════════════════════════════ */

static uint16_t mod_vppm(const uint8_t *bitsIn, uint16_t numBits,
                          uint8_t *out, uint16_t maxOut)
{
    uint16_t idx = 0;
    for (uint16_t i = 0; i < numBits && idx + 1 < maxOut; i++) {
        if (bitsIn[i] & 1u) {
            out[idx++] = 1;  /* Pulse first */
            out[idx++] = 0;
        } else {
            out[idx++] = 0;  /* Pulse last */
            out[idx++] = 1;
        }
    }
    return idx;
}

static uint16_t demod_vppm(const uint8_t *symbolsIn, uint16_t numSymbols,
                            uint8_t *bitsOut, uint16_t maxBits)
{
    /* Same as 2-PPM demodulation at the bit level */
    uint16_t bitIdx = 0;
    for (uint16_t i = 0; i + 1 < numSymbols && bitIdx < maxBits; i += 2) {
        bitsOut[bitIdx++] = (symbolsIn[i] > symbolsIn[i + 1]) ? 1u : 0u;
    }
    return bitIdx;
}

/* ══════════════════════════════════════════════════════════════════════════
 * Manchester-OOK: '1' → [1,0], '0' → [0,1]  (identical to Manchester encoding)
 * ══════════════════════════════════════════════════════════════════════════ */

static uint16_t mod_manchester_ook(const uint8_t *bitsIn, uint16_t numBits,
                                    uint8_t *out, uint16_t maxOut)
{
    uint16_t idx = 0;
    for (uint16_t i = 0; i < numBits && idx + 1 < maxOut; i++) {
        if (bitsIn[i] & 1u) {
            out[idx++] = 1;
            out[idx++] = 0;
        } else {
            out[idx++] = 0;
            out[idx++] = 1;
        }
    }
    return idx;
}

static uint16_t demod_manchester_ook(const uint8_t *symbolsIn, uint16_t numSymbols,
                                      uint8_t *bitsOut, uint16_t maxBits)
{
    uint16_t bitIdx = 0;
    for (uint16_t i = 0; i + 1 < numSymbols && bitIdx < maxBits; i += 2) {
        bitsOut[bitIdx++] = (symbolsIn[i] == 1u && symbolsIn[i + 1] == 0u) ? 1u : 0u;
    }
    return bitIdx;
}

/* ══════════════════════════════════════════════════════════════════════════
 * PUBLIC: Unified Dispatchers
 * ══════════════════════════════════════════════════════════════════════════ */

uint16_t LiFi_Mod_Modulate(LIFI_MOD_CTX *ctx,
                            const uint8_t *bitsIn, uint16_t numBits,
                            uint8_t *symbolsOut, uint16_t maxSymbols)
{
    if (ctx == 0 || bitsIn == 0 || symbolsOut == 0) return 0;

    switch (ctx->scheme) {
        case LIFI_MOD_OOK:            return mod_ook(bitsIn, numBits, symbolsOut, maxSymbols);
        case LIFI_MOD_2PPM:           return mod_2ppm(bitsIn, numBits, symbolsOut, maxSymbols);
        case LIFI_MOD_4PPM:           return mod_4ppm(bitsIn, numBits, symbolsOut, maxSymbols);
        case LIFI_MOD_VPPM:           return mod_vppm(bitsIn, numBits, symbolsOut, maxSymbols);
        case LIFI_MOD_MANCHESTER_OOK: return mod_manchester_ook(bitsIn, numBits, symbolsOut, maxSymbols);
        default:                      return mod_ook(bitsIn, numBits, symbolsOut, maxSymbols);
    }
}

uint16_t LiFi_Mod_Demodulate(LIFI_MOD_CTX *ctx,
                              const uint8_t *symbolsIn, uint16_t numSymbols,
                              uint8_t *bitsOut, uint16_t maxBits)
{
    if (ctx == 0 || symbolsIn == 0 || bitsOut == 0) return 0;

    switch (ctx->scheme) {
        case LIFI_MOD_OOK:            return demod_ook(symbolsIn, numSymbols, bitsOut, maxBits);
        case LIFI_MOD_2PPM:           return demod_2ppm(symbolsIn, numSymbols, bitsOut, maxBits);
        case LIFI_MOD_4PPM:           return demod_4ppm(symbolsIn, numSymbols, bitsOut, maxBits);
        case LIFI_MOD_VPPM:           return demod_vppm(symbolsIn, numSymbols, bitsOut, maxBits);
        case LIFI_MOD_MANCHESTER_OOK: return demod_manchester_ook(symbolsIn, numSymbols, bitsOut, maxBits);
        default:                      return demod_ook(symbolsIn, numSymbols, bitsOut, maxBits);
    }
}
