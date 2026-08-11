/**
 * @file    rx_demod.h / rx_demod.c
 * @brief   OptiLink v4 RX — Symbol demodulation + line decoding.
 *
 * Takes DPLL-recovered bits and runs them through:
 *   1. Demodulation (scheme-aware: OOK, PPM, VPPM, Manchester)
 *   2. Line decode (NRZ, Manchester, 4B5B, 8B10B...)
 *   3. De-interleave (if enabled)
 *   4. FEC decode
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#ifndef RX_DEMOD_H
#define RX_DEMOD_H

#include <stdint.h>
#include "lifi_config.h"
#include "lifi_line_codec.h"
#include "lifi_modulation.h"

#define RX_DEMOD_MAX_BITS   4096u
#define RX_DEMOD_MAX_BYTES  512u

typedef struct {
    LIFI_LINE_CODEC_CTX lineCtx;
    LIFI_MOD_CTX        modCtx;
    uint8_t  fec;
    uint8_t  interleaveEnabled;
    uint8_t  interleaveRows;
    uint8_t  interleaveCols;

    /* Internal bit accumulation buffer */
    uint8_t  bitBuf[RX_DEMOD_MAX_BITS];
    uint16_t bitCount;
} RX_DEMOD_CTX;

/**
 * @brief  Initialize demodulator from config.
 */
void RX_Demod_Init(RX_DEMOD_CTX *ctx, const LIFI_CONFIG_V4 *cfg);

/**
 * @brief  Re-configure demodulator scheme (called when AMC changes mode).
 */
void RX_Demod_Reconfigure(RX_DEMOD_CTX *ctx, uint8_t mod, uint8_t enc,
                            uint8_t fec, uint8_t interleaveEnabled);

/**
 * @brief  Accumulate a raw recovered bit into the internal buffer.
 */
void RX_Demod_AccumulateBit(RX_DEMOD_CTX *ctx, uint8_t bit);

/**
 * @brief  Flush accumulated bits through the full decode chain.
 *
 * @param  ctx      Demod context.
 * @param  dataOut  Output decoded data bytes.
 * @param  maxBytes Capacity of dataOut.
 * @param  corrections [out] FEC corrections applied.
 * @return Number of decoded bytes.
 */
uint16_t RX_Demod_Flush(RX_DEMOD_CTX *ctx, uint8_t *dataOut, uint16_t maxBytes,
                          uint16_t *corrections);

/**
 * @brief  Reset bit accumulation buffer (call at start of each frame payload).
 */
void RX_Demod_Reset(RX_DEMOD_CTX *ctx);

#endif /* RX_DEMOD_H */
