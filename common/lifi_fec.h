/**
 * @file    lifi_fec.h
 * @brief   OptiLink v4 — Forward Error Correction engine (3 tiers).
 *
 * Tier 1: Hamming(7,4)           — corrects 1 bit per 7-bit block
 * Tier 2: Reed-Solomon(15,11)    — corrects 2 symbol errors per 15-symbol block
 * Tier 3: Convolutional(2,1,3)   — rate-1/2 K=3 with Viterbi hard-decision decoder
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#ifndef LIFI_FEC_H
#define LIFI_FEC_H

#include <stdint.h>
#include "lifi_protocol.h"

/* ── Buffer size helpers ────────────────────────────────────────────────── */
/** Worst-case expansion: Conv rate-1/2 doubles the data + tail bits. */
#define LIFI_FEC_MAX_EXPANSION      2u

/* ═══════════════════════════════════════════════════════════════════════════
 * Hamming(7,4) — Tier 1
 *
 * Generator matrix G (systematic):
 *   [1 0 0 0 | 1 1 0]
 *   [0 1 0 0 | 0 1 1]
 *   [0 0 1 0 | 1 0 1]
 *   [0 0 0 1 | 1 1 1]
 *
 * Corrects 1 bit per 7-bit block.  Detects 2 bit errors.
 * Code rate: R = 4/7 ≈ 0.571
 * Coding gain: ~2.3 dB
 * ═══════════════════════════════════════════════════════════════════════════ */

/**
 * @brief  Hamming(7,4) encode.
 * @param  dataIn   Input data bits (array of 0/1 bytes).
 * @param  numBits  Number of input data bits (must be multiple of 4).
 * @param  codeOut  Output coded bits (7 bits per 4 data bits).
 * @param  maxBits  Size of codeOut buffer.
 * @return Number of coded bits written.
 */
uint16_t LiFi_FEC_Hamming_Encode(const uint8_t *dataIn, uint16_t numBits,
                                  uint8_t *codeOut, uint16_t maxBits);

/**
 * @brief  Hamming(7,4) decode with single-bit error correction.
 * @param  codeIn   Input coded bits.
 * @param  numBits  Number of coded bits (must be multiple of 7).
 * @param  dataOut  Output corrected data bits.
 * @param  maxBits  Size of dataOut buffer.
 * @param  corrections  [out] Number of single-bit errors corrected.
 * @return Number of data bits written.
 */
uint16_t LiFi_FEC_Hamming_Decode(const uint8_t *codeIn, uint16_t numBits,
                                  uint8_t *dataOut, uint16_t maxBits,
                                  uint16_t *corrections);

/* ═══════════════════════════════════════════════════════════════════════════
 * Reed-Solomon RS(15,11) over GF(2⁴) — Tier 2
 *
 * Symbol size: m = 4 bits (nibble)
 * Block: n = 15 symbols, k = 11 data symbols, 2t = 4 parity symbols
 * Corrects up to t = 2 symbol errors per block.
 * Code rate: R = 11/15 ≈ 0.733
 * Coding gain: ~3.4 dB
 *
 * Primitive polynomial: p(x) = x⁴ + x + 1  (0x13)
 * ═══════════════════════════════════════════════════════════════════════════ */

/**
 * @brief  RS(15,11) encode.
 * @param  dataIn   Input data nibbles (array of uint8_t, lower 4 bits used).
 * @param  numSymbols Number of data symbols (must be multiple of 11).
 * @param  codeOut  Output: data + parity symbols (15 per 11 input).
 * @param  maxSymbols Size of codeOut buffer.
 * @return Number of output symbols written.
 */
uint16_t LiFi_FEC_RS_Encode(const uint8_t *dataIn, uint16_t numSymbols,
                             uint8_t *codeOut, uint16_t maxSymbols);

/**
 * @brief  RS(15,11) decode with error correction (Berlekamp-Massey).
 * @param  codeIn      Input received symbols (15 per block).
 * @param  numSymbols  Number of received symbols.
 * @param  dataOut     Output corrected data symbols.
 * @param  maxSymbols  Size of dataOut buffer.
 * @param  corrections [out] Number of symbol errors corrected.
 * @return Number of data symbols written, or 0 on uncorrectable error.
 */
uint16_t LiFi_FEC_RS_Decode(const uint8_t *codeIn, uint16_t numSymbols,
                             uint8_t *dataOut, uint16_t maxSymbols,
                             uint16_t *corrections);

/* ═══════════════════════════════════════════════════════════════════════════
 * Convolutional Code (2,1,3) + Viterbi Decoder — Tier 3
 *
 * Rate: R = 1/2
 * Constraint length: K = 3
 * Generator polynomials: g1 = 7₈ = [1,1,1], g2 = 5₈ = [1,0,1]
 * Free distance: d_free = 5
 * States: 2^(K-1) = 4
 * Coding gain: ~4.0 dB
 *
 * Encoder output per input bit:
 *   c1 = u_k ⊕ u_{k-1} ⊕ u_{k-2}
 *   c2 = u_k ⊕ u_{k-2}
 * ═══════════════════════════════════════════════════════════════════════════ */

/**
 * @brief  Convolutional encode (rate 1/2, K=3).
 * @param  dataIn   Input data bits.
 * @param  numBits  Number of input data bits.
 * @param  codeOut  Output coded bits (2× expansion + tail bits).
 * @param  maxBits  Size of codeOut buffer.
 * @return Number of coded bits written.
 */
uint16_t LiFi_FEC_Conv_Encode(const uint8_t *dataIn, uint16_t numBits,
                               uint8_t *codeOut, uint16_t maxBits);

/**
 * @brief  Viterbi decode (hard-decision, 4-state trellis).
 * @param  codeIn      Input coded bit pairs.
 * @param  numBits     Number of coded bits (must be even).
 * @param  dataOut     Output decoded data bits.
 * @param  maxBits     Size of dataOut buffer.
 * @return Number of data bits recovered.
 */
uint16_t LiFi_FEC_Viterbi_Decode(const uint8_t *codeIn, uint16_t numBits,
                                  uint8_t *dataOut, uint16_t maxBits);

/* ═══════════════════════════════════════════════════════════════════════════
 * Unified FEC interface (dispatches to the selected tier)
 * ═══════════════════════════════════════════════════════════════════════════ */

/**
 * @brief  Encode data using the specified FEC scheme.
 */
uint16_t LiFi_FEC_Encode(uint8_t fecType, const uint8_t *dataIn, uint16_t numUnits,
                          uint8_t *codeOut, uint16_t maxOut);

/**
 * @brief  Decode data using the specified FEC scheme.
 */
uint16_t LiFi_FEC_Decode(uint8_t fecType, const uint8_t *codeIn, uint16_t numUnits,
                          uint8_t *dataOut, uint16_t maxOut, uint16_t *corrections);

/**
 * @brief  Get the coded output size for a given input size and FEC type.
 */
uint16_t LiFi_FEC_GetCodedSize(uint8_t fecType, uint16_t inputUnits);

#endif /* LIFI_FEC_H */
