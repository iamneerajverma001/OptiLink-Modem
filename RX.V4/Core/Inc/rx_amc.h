/**
 * @file    rx_amc.h / rx_amc.c
 * @brief   OptiLink v4 RX — Adaptive Modulation & Coding controller.
 *
 * AMC algorithm: hysteresis-based SNR → mode mapping.
 *
 * SNR thresholds (theoretical for BER target 10⁻⁵):
 *   OOK / NRZ:              SNR_min ≈  6 dB
 *   OOK / Manchester:       SNR_min ≈  6 dB  (+3 dB BW but same Pe)
 *   OOK / 4B5B:             SNR_min ≈  7 dB  (overhead penalty)
 *   2-PPM / Manchester:     SNR_min ≈  3 dB  (2× power efficiency)
 *   4-PPM / 4B5B:           SNR_min ≈  0 dB  (best power efficiency)
 *   OOK+Hamming74:          SNR_min ≈  4 dB  (2.3 dB coding gain)
 *   OOK+RS1511:             SNR_min ≈  2.5 dB
 *   2-PPM+Conv+Viterbi:     SNR_min ≈ −1 dB  (4 dB coding gain + PPM gain)
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#ifndef RX_AMC_H
#define RX_AMC_H

#include <stdint.h>
#include "lifi_config.h"

/** Number of AMC operational modes, ordered worst-to-best SNR requirement */
#define AMC_NUM_MODES   8u

typedef struct {
    uint8_t modulation;
    uint8_t encoding;
    uint8_t fec;
    float   snrThreshUp;    /**< SNR to switch TO this mode (upward)     */
    float   snrThreshDown;  /**< SNR to drop FROM this mode (downward)   */
    float   spectralEff;    /**< Bits/channel-symbol (for display)       */
} AMC_MODE_ENTRY;

typedef struct {
    AMC_MODE_ENTRY modes[AMC_NUM_MODES];
    uint8_t  currentModeIdx;
    uint8_t  enabled;
    float    snrEma;            /**< EMA of SNR input                    */
    float    snrEmaAlpha;       /**< EMA coefficient (≈0.95)             */
    uint8_t  lastModeChanged;   /**< 1 if mode changed on last Tick()    */
    uint32_t modeChanges;       /**< Total mode change events            */
} RX_AMC_CTX;

/**
 * @brief  Initialize AMC with default mode table and current config.
 */
void RX_AMC_Init(RX_AMC_CTX *ctx, const LIFI_CONFIG_V4 *cfg);

/**
 * @brief  Feed current SNR estimate (dB) into the AMC engine.
 *         Call every ~100 ms (10 Hz) or whenever SNR changes significantly.
 *
 * @param  snrDb  Current SNR estimate from RX_DSP_CTX.snrDb.
 * @return 1 if mode changed, 0 if same mode.
 */
uint8_t RX_AMC_Update(RX_AMC_CTX *ctx, float snrDb);

/**
 * @brief  Get the currently selected modulation.
 */
uint8_t RX_AMC_GetMod(const RX_AMC_CTX *ctx);

/**
 * @brief  Get the currently selected encoding.
 */
uint8_t RX_AMC_GetEnc(const RX_AMC_CTX *ctx);

/**
 * @brief  Get the currently selected FEC.
 */
uint8_t RX_AMC_GetFec(const RX_AMC_CTX *ctx);

/**
 * @brief  Get the current mode index (0 = lowest SNR mode).
 */
uint8_t RX_AMC_GetModeIdx(const RX_AMC_CTX *ctx);

/**
 * @brief  Get descriptive name of current mode (for debug printing).
 */
const char *RX_AMC_GetModeName(const RX_AMC_CTX *ctx);

#endif /* RX_AMC_H */
