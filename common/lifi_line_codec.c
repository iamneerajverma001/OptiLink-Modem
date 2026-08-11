/**
 * @file    lifi_line_codec.c
 * @brief   OptiLink v4 — Line encoding/decoding implementation.
 *
 * Implements:  NRZ, NRZ-I, Manchester, Differential Manchester, 4B5B, 8B10B.
 *
 * Design notes:
 *   - Every encoder takes byte-aligned data in and produces a bit stream out.
 *   - Every decoder takes a bit stream in and produces byte-aligned data out.
 *   - 4B5B processes data in nibble pairs (2 nibbles per byte → 10 bits out).
 *   - 8B10B uses the 5B6B + 3B4B sub-table method with running disparity.
 *   - Manchester / Diff-Manchester produce 2 channel bits per data bit.
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#include "lifi_line_codec.h"
#include "lifi_codec_table.h"

/* ══════════════════════════════════════════════════════════════════════════
 * Initialization
 * ══════════════════════════════════════════════════════════════════════════ */

void LiFi_LineCodec_Init(LIFI_LINE_CODEC_CTX *ctx, uint8_t scheme)
{
    if (ctx == 0) return;
    ctx->scheme           = scheme;
    ctx->lastBit          = 0;
    ctx->runningDisparity = -1;    /* 8B10B starts with RD- */
    ctx->nibbleBuffer     = 0;
    ctx->nibbleReady      = 0;
}

/* ══════════════════════════════════════════════════════════════════════════
 * Bit-count helpers
 * ══════════════════════════════════════════════════════════════════════════ */

uint16_t LiFi_LineCodec_GetEncodedBitCount(uint8_t scheme, uint16_t dataBytes)
{
    switch (scheme) {
        case LIFI_ENC_NRZ:
        case LIFI_ENC_NRZ_I:
            return dataBytes * 8u;
        case LIFI_ENC_MANCHESTER:
        case LIFI_ENC_DIFF_MANCHESTER:
            return dataBytes * 16u;    /* 2 channel bits per data bit */
        case LIFI_ENC_4B5B:
            return dataBytes * 10u;    /* 2 nibbles × 5 bits each */
        case LIFI_ENC_8B10B:
            return dataBytes * 10u;    /* 8 bits → 10 bits */
        default:
            return dataBytes * 8u;
    }
}

uint16_t LiFi_LineCodec_GetDecodedByteCount(uint8_t scheme, uint16_t channelBits)
{
    switch (scheme) {
        case LIFI_ENC_NRZ:
        case LIFI_ENC_NRZ_I:
            return channelBits / 8u;
        case LIFI_ENC_MANCHESTER:
        case LIFI_ENC_DIFF_MANCHESTER:
            return channelBits / 16u;
        case LIFI_ENC_4B5B:
            return channelBits / 10u;
        case LIFI_ENC_8B10B:
            return channelBits / 10u;
        default:
            return channelBits / 8u;
    }
}

/* ══════════════════════════════════════════════════════════════════════════
 * NRZ Encoder:  bit → same bit (identity mapping)
 * ══════════════════════════════════════════════════════════════════════════ */

static uint16_t encode_nrz(const uint8_t *dataIn, uint16_t dataLen,
                            uint8_t *bitsOut, uint16_t maxBits)
{
    uint16_t idx = 0;
    for (uint16_t i = 0; i < dataLen && idx < maxBits; i++) {
        for (int b = 7; b >= 0 && idx < maxBits; b--) {
            bitsOut[idx++] = (dataIn[i] >> b) & 1u;
        }
    }
    return idx;
}

/* ══════════════════════════════════════════════════════════════════════════
 * NRZ-I Encoder:  '1' → toggle output, '0' → hold output
 * ══════════════════════════════════════════════════════════════════════════ */

static uint16_t encode_nrzi(LIFI_LINE_CODEC_CTX *ctx,
                             const uint8_t *dataIn, uint16_t dataLen,
                             uint8_t *bitsOut, uint16_t maxBits)
{
    uint16_t idx = 0;
    uint8_t level = ctx->lastBit;
    for (uint16_t i = 0; i < dataLen && idx < maxBits; i++) {
        for (int b = 7; b >= 0 && idx < maxBits; b--) {
            uint8_t dataBit = (dataIn[i] >> b) & 1u;
            if (dataBit == 1u) {
                level ^= 1u;   /* Toggle on '1' */
            }
            bitsOut[idx++] = level;
        }
    }
    ctx->lastBit = level;
    return idx;
}

/* ══════════════════════════════════════════════════════════════════════════
 * Manchester Encoder:  '1' → [1,0], '0' → [0,1]
 *
 * IEEE 802.3 convention.  Guarantees a transition every bit period.
 * ══════════════════════════════════════════════════════════════════════════ */

static uint16_t encode_manchester(const uint8_t *dataIn, uint16_t dataLen,
                                   uint8_t *bitsOut, uint16_t maxBits)
{
    uint16_t idx = 0;
    for (uint16_t i = 0; i < dataLen; i++) {
        for (int b = 7; b >= 0; b--) {
            if (idx + 1 >= maxBits) return idx;
            uint8_t dataBit = (dataIn[i] >> b) & 1u;
            if (dataBit) {
                bitsOut[idx++] = 1;
                bitsOut[idx++] = 0;
            } else {
                bitsOut[idx++] = 0;
                bitsOut[idx++] = 1;
            }
        }
    }
    return idx;
}

/* ══════════════════════════════════════════════════════════════════════════
 * Differential Manchester Encoder
 *
 * Always a transition at mid-bit (for clocking).
 * '0' → transition at START of bit period (edge + mid-transition)
 * '1' → NO transition at start (only mid-transition)
 * ══════════════════════════════════════════════════════════════════════════ */

static uint16_t encode_diff_manchester(LIFI_LINE_CODEC_CTX *ctx,
                                        const uint8_t *dataIn, uint16_t dataLen,
                                        uint8_t *bitsOut, uint16_t maxBits)
{
    uint16_t idx = 0;
    uint8_t level = ctx->lastBit;

    for (uint16_t i = 0; i < dataLen; i++) {
        for (int b = 7; b >= 0; b--) {
            if (idx + 1 >= maxBits) { ctx->lastBit = level; return idx; }
            uint8_t dataBit = (dataIn[i] >> b) & 1u;

            if (dataBit == 0u) {
                /* '0': transition at bit boundary */
                level ^= 1u;
            }
            /* else '1': no transition at bit boundary */

            /* First half = current level */
            bitsOut[idx++] = level;
            /* Mid-bit transition (always) */
            level ^= 1u;
            bitsOut[idx++] = level;
        }
    }
    ctx->lastBit = level;
    return idx;
}

/* ══════════════════════════════════════════════════════════════════════════
 * 4B5B Encoder:  each nibble → 5-bit code group (via lookup table)
 *
 * Each byte produces 2 code groups = 10 channel bits.
 * ══════════════════════════════════════════════════════════════════════════ */

static uint16_t encode_4b5b(const uint8_t *dataIn, uint16_t dataLen,
                             uint8_t *bitsOut, uint16_t maxBits)
{
    uint16_t idx = 0;
    for (uint16_t i = 0; i < dataLen; i++) {
        uint8_t hiNibble = (dataIn[i] >> 4) & 0x0Fu;
        uint8_t loNibble =  dataIn[i]       & 0x0Fu;

        uint8_t code5_hi = lifi_4b5b_encode[hiNibble];
        uint8_t code5_lo = lifi_4b5b_encode[loNibble];

        /* Output high nibble code (5 bits, MSB first) */
        for (int b = 4; b >= 0 && idx < maxBits; b--) {
            bitsOut[idx++] = (code5_hi >> b) & 1u;
        }
        /* Output low nibble code (5 bits, MSB first) */
        for (int b = 4; b >= 0 && idx < maxBits; b--) {
            bitsOut[idx++] = (code5_lo >> b) & 1u;
        }
    }
    return idx;
}

/* ══════════════════════════════════════════════════════════════════════════
 * 8B10B Encoder:  byte → 10-bit code using 5B6B + 3B4B sub-tables
 *
 * Tracks Running Disparity (RD) to maintain DC balance.
 * ══════════════════════════════════════════════════════════════════════════ */

static uint16_t encode_8b10b(LIFI_LINE_CODEC_CTX *ctx,
                              const uint8_t *dataIn, uint16_t dataLen,
                              uint8_t *bitsOut, uint16_t maxBits)
{
    uint16_t idx = 0;
    int8_t rd = ctx->runningDisparity;

    for (uint16_t i = 0; i < dataLen; i++) {
        uint8_t edcba = dataIn[i] & 0x1Fu;         /* Lower 5 bits */
        uint8_t hgf   = (dataIn[i] >> 5) & 0x07u;  /* Upper 3 bits */

        /* Select 5B6B code based on current RD */
        uint8_t code6 = (rd < 0) ? lifi_5b6b_rd_neg[edcba] : lifi_5b6b_rd_pos[edcba];

        /* Count disparity of 6-bit sub-block */
        int8_t ones6 = 0;
        for (int b = 0; b < 6; b++) { if (code6 & (1u << b)) ones6++; }
        int8_t disp6 = 2 * ones6 - 6;

        /* Update RD after 6-bit sub-block */
        if (disp6 != 0) rd = (disp6 > 0) ? 1 : -1;

        /* Select 3B4B code based on updated RD */
        uint8_t code4 = (rd < 0) ? lifi_3b4b_rd_neg[hgf] : lifi_3b4b_rd_pos[hgf];

        /* Count disparity of 4-bit sub-block */
        int8_t ones4 = 0;
        for (int b = 0; b < 4; b++) { if (code4 & (1u << b)) ones4++; }
        int8_t disp4 = 2 * ones4 - 4;

        /* Update RD after 4-bit sub-block */
        if (disp4 != 0) rd = (disp4 > 0) ? 1 : -1;

        /* Output 6-bit code (MSB first) */
        for (int b = 5; b >= 0 && idx < maxBits; b--) {
            bitsOut[idx++] = (code6 >> b) & 1u;
        }
        /* Output 4-bit code (MSB first) */
        for (int b = 3; b >= 0 && idx < maxBits; b--) {
            bitsOut[idx++] = (code4 >> b) & 1u;
        }
    }

    ctx->runningDisparity = rd;
    return idx;
}

/* ══════════════════════════════════════════════════════════════════════════
 * PUBLIC: Unified Encode Dispatcher
 * ══════════════════════════════════════════════════════════════════════════ */

uint16_t LiFi_LineCodec_Encode(LIFI_LINE_CODEC_CTX *ctx,
                                const uint8_t *dataIn, uint16_t dataLen,
                                uint8_t *bitsOut, uint16_t maxBits)
{
    if (ctx == 0 || dataIn == 0 || bitsOut == 0 || dataLen == 0) return 0;

    switch (ctx->scheme) {
        case LIFI_ENC_NRZ:
            return encode_nrz(dataIn, dataLen, bitsOut, maxBits);
        case LIFI_ENC_NRZ_I:
            return encode_nrzi(ctx, dataIn, dataLen, bitsOut, maxBits);
        case LIFI_ENC_MANCHESTER:
            return encode_manchester(dataIn, dataLen, bitsOut, maxBits);
        case LIFI_ENC_DIFF_MANCHESTER:
            return encode_diff_manchester(ctx, dataIn, dataLen, bitsOut, maxBits);
        case LIFI_ENC_4B5B:
            return encode_4b5b(dataIn, dataLen, bitsOut, maxBits);
        case LIFI_ENC_8B10B:
            return encode_8b10b(ctx, dataIn, dataLen, bitsOut, maxBits);
        default:
            return encode_nrz(dataIn, dataLen, bitsOut, maxBits);
    }
}

/* ══════════════════════════════════════════════════════════════════════════
 * DECODERS
 * ══════════════════════════════════════════════════════════════════════════ */

/* NRZ decode: straight bit-to-byte packing */
static uint16_t decode_nrz(const uint8_t *bitsIn, uint16_t numBits,
                            uint8_t *dataOut, uint16_t maxBytes)
{
    uint16_t byteIdx = 0;
    uint16_t bitIdx  = 0;
    while (bitIdx + 7 < numBits && byteIdx < maxBytes) {
        uint8_t byte = 0;
        for (int b = 7; b >= 0; b--) {
            byte |= (bitsIn[bitIdx++] & 1u) << b;
        }
        dataOut[byteIdx++] = byte;
    }
    return byteIdx;
}

/* NRZ-I decode: '1' if level changed from previous, '0' if same */
static uint16_t decode_nrzi(LIFI_LINE_CODEC_CTX *ctx,
                             const uint8_t *bitsIn, uint16_t numBits,
                             uint8_t *dataOut, uint16_t maxBytes)
{
    uint16_t byteIdx = 0;
    uint16_t bitIdx  = 0;
    uint8_t prevLevel = ctx->lastBit;

    while (bitIdx + 7 < numBits && byteIdx < maxBytes) {
        uint8_t byte = 0;
        for (int b = 7; b >= 0; b--) {
            uint8_t currentLevel = bitsIn[bitIdx++] & 1u;
            uint8_t dataBit = (currentLevel != prevLevel) ? 1u : 0u;
            byte |= dataBit << b;
            prevLevel = currentLevel;
        }
        dataOut[byteIdx++] = byte;
    }
    ctx->lastBit = prevLevel;
    return byteIdx;
}

/* Manchester decode: take pairs [H,L]→1, [L,H]→0 */
static uint16_t decode_manchester(const uint8_t *bitsIn, uint16_t numBits,
                                   uint8_t *dataOut, uint16_t maxBytes)
{
    uint16_t byteIdx = 0;
    uint16_t bitIdx  = 0;

    while (bitIdx + 15 < numBits && byteIdx < maxBytes) {
        uint8_t byte = 0;
        for (int b = 7; b >= 0; b--) {
            uint8_t first  = bitsIn[bitIdx++] & 1u;
            uint8_t second = bitsIn[bitIdx++] & 1u;
            /* [1,0] → data '1', [0,1] → data '0' */
            uint8_t dataBit = (first == 1u && second == 0u) ? 1u : 0u;
            byte |= dataBit << b;
        }
        dataOut[byteIdx++] = byte;
    }
    return byteIdx;
}

/* Differential Manchester decode */
static uint16_t decode_diff_manchester(LIFI_LINE_CODEC_CTX *ctx,
                                        const uint8_t *bitsIn, uint16_t numBits,
                                        uint8_t *dataOut, uint16_t maxBytes)
{
    uint16_t byteIdx = 0;
    uint16_t bitIdx  = 0;
    uint8_t prevLevel = ctx->lastBit;

    while (bitIdx + 15 < numBits && byteIdx < maxBytes) {
        uint8_t byte = 0;
        for (int b = 7; b >= 0; b--) {
            uint8_t first  = bitsIn[bitIdx++] & 1u;
            uint8_t second = bitsIn[bitIdx++] & 1u;
            (void)second; /* Mid-bit transition always present */

            /* '0': transition at bit boundary (first != prevLevel) */
            /* '1': no transition at bit boundary (first == prevLevel) */
            uint8_t dataBit = (first == prevLevel) ? 1u : 0u;
            byte |= dataBit << b;
            prevLevel = second; /* Update to end-of-symbol level */
        }
        dataOut[byteIdx++] = byte;
    }
    ctx->lastBit = prevLevel;
    return byteIdx;
}

/* 4B5B decode: take groups of 5 bits → nibble via lookup table */
static uint16_t decode_4b5b(const uint8_t *bitsIn, uint16_t numBits,
                             uint8_t *dataOut, uint16_t maxBytes)
{
    uint16_t byteIdx = 0;
    uint16_t bitIdx  = 0;

    while (bitIdx + 9 < numBits && byteIdx < maxBytes) {
        /* Decode high nibble (5 bits) */
        uint8_t code5_hi = 0;
        for (int b = 4; b >= 0; b--) {
            code5_hi |= (bitsIn[bitIdx++] & 1u) << b;
        }
        /* Decode low nibble (5 bits) */
        uint8_t code5_lo = 0;
        for (int b = 4; b >= 0; b--) {
            code5_lo |= (bitsIn[bitIdx++] & 1u) << b;
        }

        uint8_t hiNibble = lifi_4b5b_decode[code5_hi & 0x1Fu];
        uint8_t loNibble = lifi_4b5b_decode[code5_lo & 0x1Fu];

        /* 0xFF = invalid code — treat as error, output 0x00 */
        if (hiNibble == 0xFF) hiNibble = 0;
        if (loNibble == 0xFF) loNibble = 0;

        dataOut[byteIdx++] = (hiNibble << 4) | loNibble;
    }
    return byteIdx;
}

/* 8B10B decode: take groups of 10 bits → byte via sub-table reverse lookup */
static uint16_t decode_8b10b(LIFI_LINE_CODEC_CTX *ctx,
                              const uint8_t *bitsIn, uint16_t numBits,
                              uint8_t *dataOut, uint16_t maxBytes)
{
    uint16_t byteIdx = 0;
    uint16_t bitIdx  = 0;
    int8_t rd = ctx->runningDisparity;

    while (bitIdx + 9 < numBits && byteIdx < maxBytes) {
        /* Read 6-bit sub-block */
        uint8_t code6 = 0;
        for (int b = 5; b >= 0; b--) {
            code6 |= (bitsIn[bitIdx++] & 1u) << b;
        }
        /* Read 4-bit sub-block */
        uint8_t code4 = 0;
        for (int b = 3; b >= 0; b--) {
            code4 |= (bitsIn[bitIdx++] & 1u) << b;
        }

        /* Reverse lookup: find EDCBA from 6-bit code */
        uint8_t edcba = 0;
        const uint8_t *table6 = (rd < 0) ? lifi_5b6b_rd_neg : lifi_5b6b_rd_pos;
        for (uint8_t j = 0; j < 32; j++) {
            if (table6[j] == code6) { edcba = j; break; }
        }

        /* Update RD from 6-bit sub-block */
        int8_t ones6 = 0;
        for (int b = 0; b < 6; b++) { if (code6 & (1u << b)) ones6++; }
        int8_t disp6 = 2 * ones6 - 6;
        if (disp6 != 0) rd = (disp6 > 0) ? 1 : -1;

        /* Reverse lookup: find HGF from 4-bit code */
        uint8_t hgf = 0;
        const uint8_t *table4 = (rd < 0) ? lifi_3b4b_rd_neg : lifi_3b4b_rd_pos;
        for (uint8_t j = 0; j < 8; j++) {
            if (table4[j] == code4) { hgf = j; break; }
        }

        /* Update RD from 4-bit sub-block */
        int8_t ones4 = 0;
        for (int b = 0; b < 4; b++) { if (code4 & (1u << b)) ones4++; }
        int8_t disp4 = 2 * ones4 - 4;
        if (disp4 != 0) rd = (disp4 > 0) ? 1 : -1;

        dataOut[byteIdx++] = (hgf << 5) | edcba;
    }

    ctx->runningDisparity = rd;
    return byteIdx;
}

/* ══════════════════════════════════════════════════════════════════════════
 * PUBLIC: Unified Decode Dispatcher
 * ══════════════════════════════════════════════════════════════════════════ */

uint16_t LiFi_LineCodec_Decode(LIFI_LINE_CODEC_CTX *ctx,
                                const uint8_t *bitsIn, uint16_t numBits,
                                uint8_t *dataOut, uint16_t maxBytes)
{
    if (ctx == 0 || bitsIn == 0 || dataOut == 0 || numBits == 0) return 0;

    switch (ctx->scheme) {
        case LIFI_ENC_NRZ:
            return decode_nrz(bitsIn, numBits, dataOut, maxBytes);
        case LIFI_ENC_NRZ_I:
            return decode_nrzi(ctx, bitsIn, numBits, dataOut, maxBytes);
        case LIFI_ENC_MANCHESTER:
            return decode_manchester(bitsIn, numBits, dataOut, maxBytes);
        case LIFI_ENC_DIFF_MANCHESTER:
            return decode_diff_manchester(ctx, bitsIn, numBits, dataOut, maxBytes);
        case LIFI_ENC_4B5B:
            return decode_4b5b(bitsIn, numBits, dataOut, maxBytes);
        case LIFI_ENC_8B10B:
            return decode_8b10b(ctx, bitsIn, numBits, dataOut, maxBytes);
        default:
            return decode_nrz(bitsIn, numBits, dataOut, maxBytes);
    }
}
