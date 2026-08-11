/**
 * @file    rx_amc.c
 * @brief   OptiLink v4 RX — AMC implementation.
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#include "rx_amc.h"
#include "lifi_protocol.h"
#include <string.h>

/* ══════════════════════════════════════════════════════════════════════════
 * Default AMC mode table (ordered from lowest to highest SNR requirement)
 * ══════════════════════════════════════════════════════════════════════════ */
static const AMC_MODE_ENTRY s_defaultModes[AMC_NUM_MODES] = {
    /* Idx 0: Best robustness — 2-PPM + Conv+Viterbi (needs −1 dB SNR) */
    { LIFI_MOD_2PPM,           LIFI_ENC_MANCHESTER,      LIFI_FEC_CONV_VITERBI, -2.0f,  -99.0f, 0.25f },
    /* Idx 1: OOK + RS(15,11) */
    { LIFI_MOD_OOK,            LIFI_ENC_NRZ,             LIFI_FEC_RS1511,        2.0f,   -3.0f, 0.47f },
    /* Idx 2: 2-PPM + Hamming74 */
    { LIFI_MOD_2PPM,           LIFI_ENC_NRZ,             LIFI_FEC_HAMMING74,     3.0f,    1.0f, 0.29f },
    /* Idx 3: OOK + Hamming74 + Manchester */
    { LIFI_MOD_OOK,            LIFI_ENC_MANCHESTER,      LIFI_FEC_HAMMING74,     4.0f,    2.0f, 0.29f },
    /* Idx 4: OOK + NRZ + Hamming74 */
    { LIFI_MOD_OOK,            LIFI_ENC_NRZ,             LIFI_FEC_HAMMING74,     5.0f,    3.0f, 0.57f },
    /* Idx 5: OOK + 4B5B (no FEC) */
    { LIFI_MOD_OOK,            LIFI_ENC_4B5B,            LIFI_FEC_NONE,          7.0f,    5.0f, 0.80f },
    /* Idx 6: OOK + NRZ (no FEC) */
    { LIFI_MOD_OOK,            LIFI_ENC_NRZ,             LIFI_FEC_NONE,          9.0f,    7.0f, 1.00f },
    /* Idx 7: Best throughput — 4-PPM + 8B10B (good SNR) */
    { LIFI_MOD_4PPM,           LIFI_ENC_8B10B,           LIFI_FEC_NONE,         12.0f,   10.0f, 0.80f },
};

static const char *s_modeNames[AMC_NUM_MODES] = {
    "2PPM+Manchester+Conv/Viterbi",
    "OOK+NRZ+RS(15,11)",
    "2PPM+NRZ+Hamming(7,4)",
    "OOK+Manchester+Hamming(7,4)",
    "OOK+NRZ+Hamming(7,4)",
    "OOK+4B5B",
    "OOK+NRZ (no FEC)",
    "4PPM+8B10B (max throughput)",
};

/* ══════════════════════════════════════════════════════════════════════════
 * Init
 * ══════════════════════════════════════════════════════════════════════════ */
void RX_AMC_Init(RX_AMC_CTX *ctx, const LIFI_CONFIG_V4 *cfg)
{
    if (ctx == 0) return;
    memset(ctx, 0, sizeof(*ctx));

    memcpy(ctx->modes, s_defaultModes, sizeof(s_defaultModes));

    ctx->enabled       = cfg->amcEnabled;
    ctx->snrEmaAlpha   = 0.95f;
    ctx->snrEma        = 0.0f;
    ctx->lastModeChanged = 0;
    ctx->modeChanges   = 0;

    /* Find mode matching config defaults */
    ctx->currentModeIdx = 6u;   /* Default: OOK + NRZ, no FEC */
    for (uint8_t i = 0; i < AMC_NUM_MODES; i++) {
        if (ctx->modes[i].modulation == cfg->modulation &&
            ctx->modes[i].encoding   == cfg->encoding &&
            ctx->modes[i].fec        == cfg->fec) {
            ctx->currentModeIdx = i;
            break;
        }
    }
}

/* ══════════════════════════════════════════════════════════════════════════
 * AMC Update (hysteresis state machine)
 * ══════════════════════════════════════════════════════════════════════════ */
uint8_t RX_AMC_Update(RX_AMC_CTX *ctx, float snrDb)
{
    if (ctx == 0 || !ctx->enabled) return 0;

    /* Smooth SNR with EMA */
    ctx->snrEma = ctx->snrEmaAlpha * ctx->snrEma +
                  (1.0f - ctx->snrEmaAlpha) * snrDb;

    float snr = ctx->snrEma;
    uint8_t oldMode = ctx->currentModeIdx;
    ctx->lastModeChanged = 0;

    /* Try to upgrade mode (higher SNR required) */
    if (ctx->currentModeIdx < AMC_NUM_MODES - 1u) {
        uint8_t nextIdx = ctx->currentModeIdx + 1u;
        if (snr >= ctx->modes[nextIdx].snrThreshUp) {
            ctx->currentModeIdx = nextIdx;
        }
    }

    /* Try to downgrade mode (lower SNR required) */
    if (ctx->currentModeIdx > 0u) {
        if (snr < ctx->modes[ctx->currentModeIdx].snrThreshDown) {
            ctx->currentModeIdx--;
        }
    }

    if (ctx->currentModeIdx != oldMode) {
        ctx->lastModeChanged = 1;
        ctx->modeChanges++;
        return 1u;
    }
    return 0u;
}

/* ══════════════════════════════════════════════════════════════════════════
 * Getters
 * ══════════════════════════════════════════════════════════════════════════ */
uint8_t RX_AMC_GetMod(const RX_AMC_CTX *ctx)
{
    return ctx->modes[ctx->currentModeIdx].modulation;
}

uint8_t RX_AMC_GetEnc(const RX_AMC_CTX *ctx)
{
    return ctx->modes[ctx->currentModeIdx].encoding;
}

uint8_t RX_AMC_GetFec(const RX_AMC_CTX *ctx)
{
    return ctx->modes[ctx->currentModeIdx].fec;
}

uint8_t RX_AMC_GetModeIdx(const RX_AMC_CTX *ctx)
{
    return ctx->currentModeIdx;
}

const char *RX_AMC_GetModeName(const RX_AMC_CTX *ctx)
{
    if (ctx == 0 || ctx->currentModeIdx >= AMC_NUM_MODES) return "Unknown";
    return s_modeNames[ctx->currentModeIdx];
}
