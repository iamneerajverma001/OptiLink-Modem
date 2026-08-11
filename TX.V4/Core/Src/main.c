/**
 * @file    main.c
 * @brief   OptiLink v4 TX — Main entry point and application loop (Portable).
 *
 * Flow:
 *   1. LIFI_HAL_Init()
 *   2. UART init (115200 baud)
 *   3. Config init + validation
 *   4. TX controller init
 *   5. Print menu to UART
 *   6. Main loop: poll UART → TX_Controller_Send() → Tick() on bit-clock
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#include "main.h"
#include "lifi_hal.h"
#include "lifi_config.h"
#include "tx_controller.h"
#include "tx_hw.h"
#include <string.h>
#include <stdio.h>

/* ── Private buffers ────────────────────────────────────────────────────── */
#define UART_RX_BUF_SIZE  256u
static uint8_t  s_uartRxBuf[UART_RX_BUF_SIZE];
static uint16_t s_uartRxLen = 0;

/* ── Forward declarations ───────────────────────────────────────────────── */
static void print_banner(void);
static void print_status(const LIFI_CONFIG_V4 *cfg);
static void process_uart_input(void);

/* ══════════════════════════════════════════════════════════════════════════
 * main()
 * ══════════════════════════════════════════════════════════════════════════ */
int main(void)
{
    /* ── Universal HAL Init ── */
    LIFI_HAL_Init();
    LIFI_HAL_UART_Init(115200);

    /* ── Config ── */
    LIFI_CONFIG_V4 cfg;
    LiFi_Config_V4_Init(&cfg);
    LiFi_Config_V4_Validate(&cfg);

    /* ── TX Controller ── */
    TX_Controller_Init(&cfg);

    /* ── Welcome banner ── */
    print_banner();
    print_status(&cfg);

    /* ══════════════════════════════════════════════════════════════════
     * Main loop
     * ══════════════════════════════════════════════════════════════════ */
    while (1) {
        /* ── Bit-clock tick ─────────────────────────────────────────── */
        if (TX_HW_BitClockFired()) {
            TX_Controller_Tick();
        }

        /* ── Handle UART Input ──────────────────────────────────────── */
        uint8_t byte;
        if (LIFI_HAL_UART_ReadByte(&byte)) {
            if (byte == '\r' || byte == '\n') {
                if (s_uartRxLen > 0) process_uart_input();
            } else if (s_uartRxLen < UART_RX_BUF_SIZE - 2u) {
                s_uartRxBuf[s_uartRxLen++] = byte;
            }
        }
    }
}

/* ══════════════════════════════════════════════════════════════════════════
 * UART input processor
 * ══════════════════════════════════════════════════════════════════════════ */
static void process_uart_input(void)
{
    uint16_t len = s_uartRxLen;
    if (len == 0) return;

    /* Null-terminate for string handling */
    s_uartRxBuf[len] = '\0';
    s_uartRxLen = 0;

    /* Echo */
    LIFI_HAL_UART_Print("[TX] Input: ");
    LIFI_HAL_UART_Print((char*)s_uartRxBuf);
    LIFI_HAL_UART_Print("\r\n");

    /* Transmit */
    if (!TX_Controller_IsBusy()) {
        if (TX_Controller_Send(s_uartRxBuf, len)) {
            LIFI_HAL_UART_Print("[TX] Sending...\r\n");
        } else {
            LIFI_HAL_UART_Print("[TX] ERROR: Failed to build frame.\r\n");
        }
    } else {
        LIFI_HAL_UART_Print("[TX] BUSY — try again after current transmission.\r\n");
    }
}

/* ══════════════════════════════════════════════════════════════════════════
 * Utility
 * ══════════════════════════════════════════════════════════════════════════ */
static void print_banner(void)
{
    LIFI_HAL_UART_Print("\r\n");
    LIFI_HAL_UART_Print("╔══════════════════════════════════════════════╗\r\n");
    LIFI_HAL_UART_Print("║     OptiLink LiFi Modem v4.0 — TX Node       ║\r\n");
    LIFI_HAL_UART_Print("║          [ Universal HAL Version ]           ║\r\n");
    LIFI_HAL_UART_Print("╚══════════════════════════════════════════════╝\r\n");
    LIFI_HAL_UART_Print("\r\n");
    LIFI_HAL_UART_Print("Type a message and press ENTER to transmit.\r\n\r\n");
}

static void print_status(const LIFI_CONFIG_V4 *cfg)
{
    static const char *modNames[] = {"OOK","2-PPM","4-PPM","VPPM","Manchester-OOK"};
    static const char *encNames[] = {"NRZ","NRZ-I","Manchester","Diff-Manchester","4B5B","8B10B"};
    static const char *fecNames[] = {"None","Hamming(7,4)","RS(15,11)","Conv+Viterbi"};
    static const char *frmNames[] = {"Fixed (Mode A)","Variable/HDLC (Mode B)","TLV (Mode C)"};

    char buf[128];
    LIFI_HAL_UART_Print("[CONFIG] ────────────────────────────────\r\n");
    snprintf(buf, sizeof(buf), "  Bitrate    : %lu bps\r\n", (unsigned long)cfg->bitrate);
    LIFI_HAL_UART_Print(buf);
    snprintf(buf, sizeof(buf), "  Modulation : %s\r\n", modNames[cfg->modulation]);
    LIFI_HAL_UART_Print(buf);
    snprintf(buf, sizeof(buf), "  Encoding   : %s\r\n", encNames[cfg->encoding]);
    LIFI_HAL_UART_Print(buf);
    snprintf(buf, sizeof(buf), "  FEC        : %s\r\n", fecNames[cfg->fec]);
    LIFI_HAL_UART_Print(buf);
    snprintf(buf, sizeof(buf), "  Framing    : %s\r\n", frmNames[cfg->framing]);
    LIFI_HAL_UART_Print(buf);
    snprintf(buf, sizeof(buf), "  AMC        : %s\r\n", cfg->amcEnabled ? "ON" : "OFF");
    LIFI_HAL_UART_Print(buf);
    snprintf(buf, sizeof(buf), "  Interleave : %s\r\n", cfg->interleaveEnabled ? "ON" : "OFF");
    LIFI_HAL_UART_Print(buf);
    LIFI_HAL_UART_Print("[CONFIG] ────────────────────────────────\r\n\r\n");
}
