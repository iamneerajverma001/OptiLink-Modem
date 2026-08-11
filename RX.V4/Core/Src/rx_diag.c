/**
 * @file    rx_diag.c
 * @brief   OptiLink v4 RX — Diagnostics implementation.
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#include "rx_diag.h"
#include "lifi_hal.h"
#include <string.h>
#include <stdio.h>

static void uart_print(const char *str)
{
    LIFI_HAL_UART_Print(str);
}

void RX_Diag_Init(RX_DIAG_CTX *ctx, DIAG_FORMAT format, uint32_t intervalMs)
{
    if (ctx == 0) return;
    ctx->format      = format;
    ctx->intervalMs  = intervalMs;
    ctx->lastPrintMs = 0;
}

void RX_Diag_Tick(RX_DIAG_CTX *ctx,
                   const RX_DSP_CTX  *dsp,
                   const RX_DPLL_CTX *dpll,
                   const RX_MAC_CTX  *mac,
                   const RX_AMC_CTX  *amc)
{
    if (ctx == 0 || ctx->intervalMs == 0) return;
    uint32_t now = LIFI_HAL_GetTickMs();
    if (now - ctx->lastPrintMs >= ctx->intervalMs) {
        ctx->lastPrintMs = now;
        RX_Diag_Print(ctx->format, dsp, dpll, mac, amc);
    }
}

void RX_Diag_Print(DIAG_FORMAT format,
                    const RX_DSP_CTX  *dsp,
                    const RX_DPLL_CTX *dpll,
                    const RX_MAC_CTX  *mac,
                    const RX_AMC_CTX  *amc)
{
    char buf[320];

    if (format == DIAG_FORMAT_JSON) {
        snprintf(buf, sizeof(buf),
            "{\"snr_db\":%.1f,\"agc\":%.2f,\"envelope\":%.2f,"
            "\"pll_locked\":%d,\"pll_err\":%.4f,"
            "\"frames_ok\":%lu,\"crc_fail\":%lu,\"bytes_rx\":%lu,"
            "\"amc_mode\":\"%s\",\"amc_changes\":%lu}\r\n",
            dsp  ? dsp->snrDb              : 0.0f,
            dsp  ? dsp->agcGain            : 0.0f,
            dsp  ? dsp->envelope           : 0.0f,
            dpll ? dpll->locked            : 0,
            dpll ? dpll->phaseError        : 0.0f,
            mac  ? (unsigned long)mac->framesOk       : 0UL,
            mac  ? (unsigned long)mac->framesCrcFail  : 0UL,
            mac  ? (unsigned long)mac->bytesReceived  : 0UL,
            amc  ? RX_AMC_GetModeName(amc) : "N/A",
            amc  ? (unsigned long)amc->modeChanges    : 0UL
        );
        uart_print(buf);

    } else if (format == DIAG_FORMAT_CSV) {
        snprintf(buf, sizeof(buf),
            "%.1f,%.2f,%.2f,%d,%.4f,%lu,%lu,%lu,%u\r\n",
            dsp  ? dsp->snrDb              : 0.0f,
            dsp  ? dsp->agcGain            : 0.0f,
            dsp  ? dsp->envelope           : 0.0f,
            dpll ? dpll->locked            : 0,
            dpll ? dpll->phaseError        : 0.0f,
            mac  ? (unsigned long)mac->framesOk       : 0UL,
            mac  ? (unsigned long)mac->framesCrcFail  : 0UL,
            mac  ? (unsigned long)mac->bytesReceived  : 0UL,
            amc  ? RX_AMC_GetModeIdx(amc)  : 0u
        );
        uart_print(buf);

    } else {
        /* TEXT format (default) */
        uart_print("\r\n[DIAG] ═══════════════════════════════════════\r\n");

        snprintf(buf, sizeof(buf), "  SNR     : %+.1f dB\r\n",
                 dsp ? dsp->snrDb : 0.0f);
        uart_print(buf);

        snprintf(buf, sizeof(buf), "  AGC     : %.2f  |  Envelope: %.2f\r\n",
                 dsp ? dsp->agcGain : 0.0f,
                 dsp ? dsp->envelope : 0.0f);
        uart_print(buf);

        snprintf(buf, sizeof(buf), "  DPLL    : %s  |  Phase Err: %+.4f\r\n",
                 (dpll && dpll->locked) ? "LOCKED  " : "UNLOCKED",
                 dpll ? dpll->phaseError : 0.0f);
        uart_print(buf);

        snprintf(buf, sizeof(buf), "  Frames  : OK=%lu  CRC_Fail=%lu\r\n",
                 mac ? (unsigned long)mac->framesOk      : 0UL,
                 mac ? (unsigned long)mac->framesCrcFail : 0UL);
        uart_print(buf);

        snprintf(buf, sizeof(buf), "  Bytes   : %lu RX\r\n",
                 mac ? (unsigned long)mac->bytesReceived : 0UL);
        uart_print(buf);

        if (amc && amc->enabled) {
            snprintf(buf, sizeof(buf), "  AMC     : [%u] %s\r\n",
                     RX_AMC_GetModeIdx(amc), RX_AMC_GetModeName(amc));
            uart_print(buf);
        } else {
            uart_print("  AMC     : OFF (fixed mode)\r\n");
        }

        uart_print("[DIAG] ═══════════════════════════════════════\r\n");
    }
}
