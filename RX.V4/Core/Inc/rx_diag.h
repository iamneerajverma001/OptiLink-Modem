/**
 * @file    rx_diag.h
 * @brief   OptiLink v4 RX — Diagnostics and telemetry module.
 *
 * Aggregates all subsystem metrics and formats them for serial output.
 * Supports: human-readable text, JSON, and CSV modes.
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#ifndef RX_DIAG_H
#define RX_DIAG_H

#include <stdint.h>
#include "rx_dsp.h"
#include "rx_dpll.h"
#include "rx_mac.h"
#include "rx_amc.h"

typedef enum {
    DIAG_FORMAT_TEXT = 0,
    DIAG_FORMAT_JSON = 1,
    DIAG_FORMAT_CSV  = 2,
} DIAG_FORMAT;

typedef struct {
    DIAG_FORMAT format;
    uint32_t    intervalMs;     /**< How often to print (0 = manual only)  */
    uint32_t    lastPrintMs;    /**< HAL_GetTick() at last print            */
} RX_DIAG_CTX;

/**
 * @brief  Initialize diagnostics.
 */
void RX_Diag_Init(RX_DIAG_CTX *ctx, DIAG_FORMAT format, uint32_t intervalMs);

/**
 * @brief  Call every main-loop iteration.
 *         Prints if intervalMs has elapsed since last print.
 */
void RX_Diag_Tick(RX_DIAG_CTX *ctx,
                   const RX_DSP_CTX  *dsp,
                   const RX_DPLL_CTX *dpll,
                   const RX_MAC_CTX  *mac,
                   const RX_AMC_CTX  *amc);

/**
 * @brief  Force an immediate diagnostic print.
 */
void RX_Diag_Print(DIAG_FORMAT format,
                    const RX_DSP_CTX  *dsp,
                    const RX_DPLL_CTX *dpll,
                    const RX_MAC_CTX  *mac,
                    const RX_AMC_CTX  *amc);

#endif /* RX_DIAG_H */
