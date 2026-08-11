/**
 * @file    lifi_config.h
 * @brief   OptiLink v4 — Unified configuration structure for both TX and RX.
 *
 * Every runtime-tunable parameter lives here. The struct is designed so that
 * all fields can be changed at runtime without recompilation.  DPLL loop-
 * filter gains (Kp, Ki) are automatically computed from ωn and ζ.
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#ifndef LIFI_CONFIG_V4_H
#define LIFI_CONFIG_V4_H

#include <stdint.h>
#include "lifi_protocol.h"

/**
 * @brief  Master configuration register.
 *
 * All fields are public.  Use LiFi_Config_Init() to populate defaults,
 * then override individual fields before starting the modem.
 */
typedef struct {
    /* ── PHY Layer Selection ─────────────────────────────────────────────── */
    uint8_t  modulation;            /**< LIFI_MOD_xxx enum value               */
    uint8_t  encoding;              /**< LIFI_ENC_xxx enum value               */
    uint8_t  fec;                   /**< LIFI_FEC_xxx enum value               */
    uint8_t  framing;               /**< LIFI_FRAME_xxx enum value             */

    /* ── Interleaving ────────────────────────────────────────────────────── */
    uint8_t  interleaveEnabled;     /**< 0 = off, 1 = on                       */
    uint8_t  interleaveRows;        /**< Number of FEC codewords per block      */
    uint8_t  interleaveCols;        /**< Codeword length (symbols)              */

    /* ── Timing ──────────────────────────────────────────────────────────── */
    uint32_t bitrate;               /**< Nominal data rate (bps). 50–2000.     */
    uint32_t adcRate;               /**< ADC sample rate (Hz)                  */
    uint16_t samplesPerBit;         /**< = adcRate / bitrate                   */
    uint16_t samplesPerHalfBit;     /**< = samplesPerBit / 2                   */
    uint32_t syncWord;              /**< 32-bit sync word                      */
    uint16_t preambleBits;          /**< Number of preamble '0' bits           */

    /* ── DSP Front-End ───────────────────────────────────────────────────── */
    float    agcStepSize;           /**< μ_AGC: 0.001 – 0.01                   */
    float    agcReference;          /**< A_ref: desired output amplitude       */
    float    noiseEstAlpha;         /**< β: EMA coefficient for noise floor    */
    float    envelopeRise;          /**< Envelope tracker attack rate          */
    float    envelopeFall;          /**< Envelope tracker decay rate           */

    /* ── DPLL / Timing Recovery ──────────────────────────────────────────── */
    float    dpllOmegaN;            /**< Natural frequency ωn (rad/s)          */
    float    dpllZeta;              /**< Damping factor ζ                      */
    float    dpllKp;                /**< Proportional gain (auto-computed)     */
    float    dpllKi;                /**< Integral gain (auto-computed)         */
    float    dpllLockThreshold;     /**< Phase-error threshold to declare lock */
    float    dpllUnlockThreshold;   /**< Phase-error threshold to declare lost */
    float    eyeOffset;             /**< Optimal sampling point within half-bit*/

    /* ── Sync Detection ──────────────────────────────────────────────────── */
    float    syncCorrThreshold;     /**< Normalized correlation threshold (ρ)  */
    uint8_t  syncUseCorrelator;     /**< 0 = shift-register, 1 = correlator   */

    /* ── MAC / Framing ───────────────────────────────────────────────────── */
    uint16_t maxPayload;            /**< Maximum payload bytes per frame       */
    uint16_t maxChunk;              /**< Fragment size for TX fragmentation    */
    uint16_t packetTimeoutMs;       /**< RX timeout before aborting reception  */
    uint16_t interPacketGapMs;      /**< Idle time between fragments (TX)     */
    uint16_t packetGapMs;           /**< Minimum gap after preamble (TX)      */

    /* ── AMC (Adaptive Modulation & Coding) ───────────────────────────── */
    uint8_t  amcEnabled;            /**< 0 = fixed mode, 1 = auto-adapt       */
    float    amcSnrUpThresholds[LIFI_AMC_MODE_COUNT];   /**< SNR to upgrade   */
    float    amcSnrDownThresholds[LIFI_AMC_MODE_COUNT]; /**< SNR to downgrade */
    uint8_t  amcHoldCount;          /**< Consecutive good packets before upgrade*/
    uint8_t  amcCurrentMode;        /**< Current AMC mode index                */

    /* ── Dimming (VPPM only) ─────────────────────────────────────────────── */
    float    dimmingRatio;          /**< d ∈ [0.1, 0.9]; 0.5 = symmetric     */

    /* ── Debug / Telemetry ───────────────────────────────────────────────── */
    uint8_t  debugLevel;            /**< 0=off, 1=summary, 2=per-packet, 3=per-sample */
    uint8_t  eyeDiagramEnabled;     /**< 1 = capture eye-diagram samples       */
    uint8_t  telemetryBinary;       /**< 0 = human-readable, 1 = binary struct */

} LIFI_CONFIG_V4;

/**
 * @brief  Initialize configuration with sensible defaults.
 * @param  cfg  Pointer to config struct to populate.
 *
 * After calling this, all DPLL gains (Kp, Ki) are automatically computed
 * from the specified ωn, ζ, and signal parameters.
 */
void LiFi_Config_V4_Init(LIFI_CONFIG_V4 *cfg);

/**
 * @brief  Get pointer to the global (singleton) config.
 * @return Const pointer to the active configuration.
 */
const LIFI_CONFIG_V4* LiFi_Config_V4_Get(void);

/**
 * @brief  Recompute DPLL Kp and Ki from current ωn, ζ, and timing params.
 * @param  cfg  Config struct (dpllKp and dpllKi will be overwritten).
 *
 * Uses the bilinear-transform design equations:
 *   Kp = (4ζωnTs) / (1 + 2ζωnTs + (ωnTs)²)  / Kd
 *   Ki = (4(ωnTs)²) / (1 + 2ζωnTs + (ωnTs)²) / Kd
 * where Kd = 2πA²/Ts is the Gardner TED gain.
 */
void LiFi_Config_V4_ComputeDPLLGains(LIFI_CONFIG_V4 *cfg);

/**
 * @brief  Validate all fields and clamp to safe ranges.
 * @param  cfg  Config struct to validate.
 * @return 0 if all fields are valid, nonzero if any were clamped.
 */
uint8_t LiFi_Config_V4_Validate(LIFI_CONFIG_V4 *cfg);

#endif /* LIFI_CONFIG_V4_H */
