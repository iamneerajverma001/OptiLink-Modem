/**
 * @file    rx_sync.h
 * @brief   OptiLink v4 RX — Sync word detection via matched-filter correlator.
 *
 * Method: sliding normalized cross-correlation of received bit stream
 *         against known 32-bit sync word.
 *
 * SNR improvement over v3 shift-register: 10·log10(N) = 15 dB for N=32.
 * Theoretical basis: Neyman-Pearson optimal detector for known signal in AWGN.
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#ifndef RX_SYNC_H
#define RX_SYNC_H

#include <stdint.h>

#define RX_SYNC_CORR_WIN    32u    /**< Correlator window = sync word length */

/**
 * @brief  Sync detector context.
 */
typedef struct {
    uint32_t syncWord;          /**< Target sync word                       */
    uint32_t shiftReg;          /**< 32-bit shift register of received bits */
    float    corrThreshold;     /**< Normalized ρ threshold (0.75 default) */
    uint8_t  locked;            /**< 1 if sync was detected                 */
    uint8_t  useCorrelator;     /**< 1 = correlator, 0 = shift-reg exact   */
    uint32_t bitsScanned;       /**< Total bits scanned since last reset    */
    uint32_t syncCount;         /**< Number of successful sync detections   */
} RX_SYNC_CTX;

/**
 * @brief  Initialize sync detector.
 * @param  syncWord         32-bit sync pattern to search for.
 * @param  corrThreshold    Normalized correlation threshold ρ ∈ [0.3, 0.99].
 * @param  useCorrelator    1 = correlator (recommended), 0 = exact match.
 */
void RX_Sync_Init(RX_SYNC_CTX *ctx, uint32_t syncWord,
                   float corrThreshold, uint8_t useCorrelator);

/**
 * @brief  Reset sync state (search from scratch).
 */
void RX_Sync_Reset(RX_SYNC_CTX *ctx);

/**
 * @brief  Feed one received bit into the sync detector.
 *
 * @param  ctx  Sync context.
 * @param  bit  Received bit (0 or 1).
 * @return 1 if sync is detected after this bit, 0 otherwise.
 *
 * When this returns 1, the next bit arriving is the first bit of the header.
 */
uint8_t RX_Sync_Feed(RX_SYNC_CTX *ctx, uint8_t bit);

/**
 * @brief  Compute normalized correlation between shift register and sync word.
 *
 * ρ = (matching bits / 32) × 2 - 1   ∈ [-1, +1]
 *   = 1.0 for perfect match, -1.0 for perfect mismatch.
 *
 * Detection rule: sync if ρ > threshold.
 *
 * @param  received  32-bit received word.
 * @param  syncWord  32-bit expected sync word.
 * @return Normalized correlation ρ.
 */
float RX_Sync_Correlate(uint32_t received, uint32_t syncWord);

#endif /* RX_SYNC_H */
