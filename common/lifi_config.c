/**
 * @file    lifi_config.c
 * @brief   OptiLink v4 — Configuration defaults, DPLL gain computation, validation.
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#include "lifi_config.h"
#include <math.h>
#include <string.h>

/* ── Global singleton ──────────────────────────────────────────────────── */
static LIFI_CONFIG_V4 g_cfg;
static uint8_t g_initialized = 0;

/* ══════════════════════════════════════════════════════════════════════════
 * Helper: clamp float to [lo, hi]
 * ══════════════════════════════════════════════════════════════════════════ */
static float clampf(float v, float lo, float hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

/* ══════════════════════════════════════════════════════════════════════════
 * DPLL gain auto-computation
 *
 * Design equations (bilinear transform of continuous-time 2nd-order PLL):
 *
 *   denominator = 1 + 2ζωnTs + (ωnTs)²
 *   Kp = (4ζωnTs / Kd) / denominator
 *   Ki = (4(ωnTs)² / Kd) / denominator
 *
 * where:
 *   Kd = TED gain = 2π·A²/Ts  (Gardner TED with rectangular pulses)
 *   Ts = symbol period = 1/bitrate
 *   A  = normalized signal amplitude ≈ 1.0 (after AGC)
 * ══════════════════════════════════════════════════════════════════════════ */
void LiFi_Config_V4_ComputeDPLLGains(LIFI_CONFIG_V4 *cfg)
{
    if (cfg == 0 || cfg->bitrate == 0) return;

    float Ts   = 1.0f / (float)cfg->bitrate;
    float wn   = cfg->dpllOmegaN;
    float zeta = cfg->dpllZeta;

    /* Normalized TED gain (assumes AGC drives amplitude to ~1.0) */
    float Kd = 2.0f * 3.14159265f * 1.0f / Ts;

    float wnTs  = wn * Ts;
    float denom = 1.0f + 2.0f * zeta * wnTs + wnTs * wnTs;

    if (denom < 1e-6f) denom = 1e-6f;   /* Safety against degenerate params */
    if (Kd    < 1e-6f) Kd    = 1e-6f;

    cfg->dpllKp = (4.0f * zeta * wnTs) / (Kd * denom);
    cfg->dpllKi = (4.0f * wnTs * wnTs) / (Kd * denom);
}

/* ══════════════════════════════════════════════════════════════════════════
 * Default initialization
 * ══════════════════════════════════════════════════════════════════════════ */
void LiFi_Config_V4_Init(LIFI_CONFIG_V4 *cfg)
{
    if (cfg == 0) return;

    memset(cfg, 0, sizeof(*cfg));

    /* ── PHY Layer Defaults ──────────────────────────────────────────── */
    cfg->modulation         = LIFI_MOD_OOK;
    cfg->encoding           = LIFI_ENC_MANCHESTER;
    cfg->fec                = LIFI_FEC_NONE;
    cfg->framing            = LIFI_FRAME_FIXED;

    /* ── Interleaving ────────────────────────────────────────────────── */
    cfg->interleaveEnabled  = 0;
    cfg->interleaveRows     = 4;
    cfg->interleaveCols     = 7;   /* Matches Hamming(7,4) codeword length */

    /* ── Timing ──────────────────────────────────────────────────────── */
    cfg->bitrate            = LIFI_DEFAULT_BITRATE;       /* 400 bps  */
    cfg->adcRate            = LIFI_DEFAULT_ADC_RATE;      /* 12800 Hz */
    cfg->samplesPerBit      = LIFI_DEFAULT_SPB;           /* 32       */
    cfg->samplesPerHalfBit  = LIFI_DEFAULT_SPHB;          /* 16       */
    cfg->syncWord           = LIFI_SYNC_WORD;
    cfg->preambleBits       = LIFI_PREAMBLE_BITS_DEFAULT; /* 32       */

    /* ── DSP Front-End ───────────────────────────────────────────────── */
    cfg->agcStepSize        = 0.005f;
    cfg->agcReference       = 2048.0f;   /* 12-bit ADC midrange */
    cfg->noiseEstAlpha      = 0.99f;
    cfg->envelopeRise       = 0.85f;
    cfg->envelopeFall       = 0.10f;

    /* ── DPLL ────────────────────────────────────────────────────────── */
    cfg->dpllOmegaN         = 2.0f * 3.14159265f * 8.0f;  /* 8 Hz BW (2% of 400 bps) */
    cfg->dpllZeta           = 0.707f;                       /* Critically damped        */
    cfg->dpllLockThreshold  = 4.0f;
    cfg->dpllUnlockThreshold= 8.0f;
    cfg->eyeOffset          = 14.0f;

    /* ── Sync Detection ──────────────────────────────────────────────── */
    cfg->syncCorrThreshold  = 0.75f;     /* Normalized correlation ρ ≥ 0.75 */
    cfg->syncUseCorrelator  = 1;         /* Default: use matched-filter      */

    /* ── MAC / Framing ───────────────────────────────────────────────── */
    cfg->maxPayload         = LIFI_MAX_PAYLOAD_FIXED;
    cfg->maxChunk           = LIFI_MAX_CHUNK_DEFAULT;
    cfg->packetTimeoutMs    = 2500;
    cfg->interPacketGapMs   = 60;
    cfg->packetGapMs        = 5;

    /* ── AMC ─────────────────────────────────────────────────────────── */
    cfg->amcEnabled         = 0;         /* Off by default (fixed mode)      */
    cfg->amcCurrentMode     = LIFI_AMC_MODE_BALANCED;

    /* Default SNR thresholds (dB) for mode upgrade */
    cfg->amcSnrUpThresholds[0]   =  0.0f;   /* Emergency — always available  */
    cfg->amcSnrUpThresholds[1]   =  8.0f;   /* Robust                        */
    cfg->amcSnrUpThresholds[2]   = 14.0f;   /* Balanced                      */
    cfg->amcSnrUpThresholds[3]   = 20.0f;   /* Fast                          */
    cfg->amcSnrUpThresholds[4]   = 25.0f;   /* Maximum                       */

    /* Downgrade thresholds (3 dB hysteresis below upgrade) */
    cfg->amcSnrDownThresholds[0] =  0.0f;
    cfg->amcSnrDownThresholds[1] =  5.0f;
    cfg->amcSnrDownThresholds[2] = 11.0f;
    cfg->amcSnrDownThresholds[3] = 17.0f;
    cfg->amcSnrDownThresholds[4] = 22.0f;

    cfg->amcHoldCount       = 5;    /* 5 consecutive good packets before upgrade */

    /* ── Dimming ─────────────────────────────────────────────────────── */
    cfg->dimmingRatio       = 0.5f; /* Symmetric — max performance */

    /* ── Debug ───────────────────────────────────────────────────────── */
    cfg->debugLevel         = 1;    /* Summary mode */
    cfg->eyeDiagramEnabled  = 0;
    cfg->telemetryBinary    = 0;    /* Human-readable by default */

    /* ── Compute derived DPLL gains ──────────────────────────────────── */
    LiFi_Config_V4_ComputeDPLLGains(cfg);

    /* ── Copy to global singleton ────────────────────────────────────── */
    g_cfg = *cfg;
    g_initialized = 1;
}

/* ══════════════════════════════════════════════════════════════════════════
 * Singleton accessor
 * ══════════════════════════════════════════════════════════════════════════ */
const LIFI_CONFIG_V4* LiFi_Config_V4_Get(void)
{
    return &g_cfg;
}

/* ══════════════════════════════════════════════════════════════════════════
 * Validation — clamp all fields to safe ranges, return nonzero if any changed
 * ══════════════════════════════════════════════════════════════════════════ */
uint8_t LiFi_Config_V4_Validate(LIFI_CONFIG_V4 *cfg)
{
    uint8_t modified = 0;
    LIFI_CONFIG_V4 orig = *cfg;

    /* PHY enums */
    if (cfg->modulation >= LIFI_MOD_COUNT) { cfg->modulation = LIFI_MOD_OOK; modified = 1; }
    if (cfg->encoding   >= LIFI_ENC_COUNT) { cfg->encoding   = LIFI_ENC_NRZ; modified = 1; }
    if (cfg->fec        >= LIFI_FEC_COUNT) { cfg->fec        = LIFI_FEC_NONE; modified = 1; }
    if (cfg->framing    >= LIFI_FRAME_COUNT){ cfg->framing   = LIFI_FRAME_FIXED; modified = 1; }

    /* Timing */
    if (cfg->bitrate < 50)    { cfg->bitrate = 50;   modified = 1; }
    if (cfg->bitrate > 2000)  { cfg->bitrate = 2000; modified = 1; }
    if (cfg->adcRate < 1000)  { cfg->adcRate = 1000;  modified = 1; }
    if (cfg->adcRate > 100000){ cfg->adcRate = 100000; modified = 1; }

    /* Recompute derived timing */
    cfg->samplesPerBit     = (uint16_t)(cfg->adcRate / cfg->bitrate);
    cfg->samplesPerHalfBit = cfg->samplesPerBit / 2;
    if (cfg->samplesPerBit < 4) { cfg->samplesPerBit = 4; cfg->samplesPerHalfBit = 2; modified = 1; }

    /* DSP */
    cfg->agcStepSize   = clampf(cfg->agcStepSize,   0.0001f, 0.1f);
    cfg->agcReference  = clampf(cfg->agcReference,   100.0f, 4000.0f);
    cfg->noiseEstAlpha = clampf(cfg->noiseEstAlpha,  0.9f, 0.9999f);
    cfg->envelopeRise  = clampf(cfg->envelopeRise,   0.01f, 5.0f);
    cfg->envelopeFall  = clampf(cfg->envelopeFall,   0.01f, 5.0f);

    /* DPLL */
    cfg->dpllOmegaN = clampf(cfg->dpllOmegaN, 1.0f, 500.0f);
    cfg->dpllZeta   = clampf(cfg->dpllZeta,   0.1f, 2.0f);
    cfg->dpllLockThreshold   = clampf(cfg->dpllLockThreshold,   0.5f, 50.0f);
    cfg->dpllUnlockThreshold = clampf(cfg->dpllUnlockThreshold, 1.0f, 100.0f);
    cfg->eyeOffset  = clampf(cfg->eyeOffset, 1.0f, (float)(cfg->samplesPerHalfBit - 1));

    /* Sync */
    cfg->syncCorrThreshold = clampf(cfg->syncCorrThreshold, 0.3f, 0.99f);

    /* MAC */
    if (cfg->maxPayload > LIFI_MAX_PAYLOAD_VARIABLE) { cfg->maxPayload = LIFI_MAX_PAYLOAD_VARIABLE; modified = 1; }
    if (cfg->maxChunk == 0 || cfg->maxChunk > cfg->maxPayload) { cfg->maxChunk = 24; modified = 1; }

    /* AMC */
    cfg->amcHoldCount = (cfg->amcHoldCount < 1) ? 1 : cfg->amcHoldCount;

    /* Dimming */
    cfg->dimmingRatio = clampf(cfg->dimmingRatio, 0.1f, 0.9f);

    /* Debug */
    if (cfg->debugLevel > 3) cfg->debugLevel = 3;

    /* Recompute DPLL gains with validated params */
    LiFi_Config_V4_ComputeDPLLGains(cfg);

    /* Detect if validation changed anything beyond DPLL auto-calc */
    if (orig.modulation != cfg->modulation || orig.encoding != cfg->encoding ||
        orig.fec != cfg->fec || orig.bitrate != cfg->bitrate)
    {
        modified = 1;
    }

    /* Sync to singleton */
    g_cfg = *cfg;
    g_initialized = 1;

    return modified;
}
