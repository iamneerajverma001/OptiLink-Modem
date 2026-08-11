/**
 * @file    lifi_line_codec.h
 * @brief   OptiLink v4 — Line encoding/decoding engine (6 schemes).
 *
 * Supported schemes:
 *   NRZ, NRZ-I, Manchester, Differential Manchester, 4B5B, 8B10B
 *
 * All functions are stateless at the per-call level.  State (e.g., NRZ-I
 * toggle, 8B10B running disparity) is tracked in a context struct that
 * the caller passes in.
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#ifndef LIFI_LINE_CODEC_H
#define LIFI_LINE_CODEC_H

#include <stdint.h>
#include "lifi_protocol.h"

/* ── Maximum expansion factor: Manchester / 8B10B have 2× or 1.25× ────── */
#define LIFI_CODEC_MAX_EXPANSION    2u

/**
 * @brief  Codec context — maintains state across calls.
 *
 * Must be initialized with LiFi_LineCodec_Init() before use.
 */
typedef struct {
    uint8_t  scheme;            /**< LIFI_ENC_xxx enum value                 */
    uint8_t  lastBit;           /**< Previous output bit (for NRZ-I, Diff-M) */
    int8_t   runningDisparity;  /**< 8B10B RD state (+1 or -1)               */
    uint8_t  nibbleBuffer;      /**< Partial nibble for 4B5B byte→nibble     */
    uint8_t  nibbleReady;       /**< 0 or 1: is nibbleBuffer valid?          */
} LIFI_LINE_CODEC_CTX;

/**
 * @brief  Initialize the codec context for a given encoding scheme.
 */
void LiFi_LineCodec_Init(LIFI_LINE_CODEC_CTX *ctx, uint8_t scheme);

/**
 * @brief  Encode a block of data bytes into channel symbols (bits).
 *
 * @param  ctx       Codec context (maintains state between calls).
 * @param  dataIn    Input data bytes.
 * @param  dataLen   Number of input bytes.
 * @param  bitsOut   Output bit buffer (caller must allocate enough space).
 * @param  maxBits   Size of bitsOut buffer.
 * @return Number of bits written to bitsOut, or 0 on error.
 *
 * Output expansion depends on scheme:
 *   NRZ, NRZ-I:     dataLen × 8 bits
 *   Manchester:      dataLen × 16 bits (2× expansion)
 *   Diff-Manchester: dataLen × 16 bits
 *   4B5B:           dataLen × 10 bits (2 nibbles × 5 bits each)
 *   8B10B:          dataLen × 10 bits
 */
uint16_t LiFi_LineCodec_Encode(LIFI_LINE_CODEC_CTX *ctx,
                                const uint8_t *dataIn, uint16_t dataLen,
                                uint8_t *bitsOut, uint16_t maxBits);

/**
 * @brief  Decode channel bits back to data bytes.
 *
 * @param  ctx       Codec context.
 * @param  bitsIn    Input bit buffer (channel symbols).
 * @param  numBits   Number of input bits.
 * @param  dataOut   Output data byte buffer.
 * @param  maxBytes  Size of dataOut buffer.
 * @return Number of bytes written to dataOut, or 0 on error.
 */
uint16_t LiFi_LineCodec_Decode(LIFI_LINE_CODEC_CTX *ctx,
                                const uint8_t *bitsIn, uint16_t numBits,
                                uint8_t *dataOut, uint16_t maxBytes);

/**
 * @brief  Get the number of channel bits required for a given number of data bytes.
 */
uint16_t LiFi_LineCodec_GetEncodedBitCount(uint8_t scheme, uint16_t dataBytes);

/**
 * @brief  Get the number of data bytes that decode from a given number of channel bits.
 */
uint16_t LiFi_LineCodec_GetDecodedByteCount(uint8_t scheme, uint16_t channelBits);

#endif /* LIFI_LINE_CODEC_H */
