/**
 * @file    main.c
 * @brief   OptiLink v4 RX — Main entry point and application loop (Portable).
 *
 * Main loop flow:
 *   1. LIFI_HAL_Init()
 *   2. Config init
 *   3. Subsystem init: DSP, DPLL, MAC, AMC, Diagnostics
 *   4. RX_HW_Start()
 *   5. Main loop:
 *       a. Get new ADC sample block (DMA/polling flag)
 *       b. DSP process (AGC, DC remove, envelope, SNR)
 *       c. DPLL feed — recover bits one by one
 *       d. MAC feed each recovered bit
 *       e. If message ready: print to UART
 *       f. AMC update (10 Hz)
 *       g. Diagnostics tick
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#include "main.h"
#include "lifi_hal.h"
#include "lifi_config.h"
#include "rx_hw.h"
#include "rx_dsp.h"
#include "rx_dpll.h"
#include "rx_mac.h"
#include "rx_amc.h"
#include "rx_diag.h"
#include <string.h>
#include <stdio.h>

/* ── Subsystem contexts ─────────────────────────────────────────────────── */
static LIFI_CONFIG_V4 s_cfg;
static RX_DSP_CTX     s_dsp;
static RX_DPLL_CTX    s_dpll;
static RX_MAC_CTX     s_mac;
static RX_AMC_CTX     s_amc;
static RX_DIAG_CTX    s_diag;

/* ── ADC sample buffer ──────────────────────────────────────────────────── */
static uint16_t s_adcSamples[LIFI_HAL_RX_BLOCK_SIZE];

/* ── Float DSP output ───────────────────────────────────────────────────── */
static float s_dspOut[LIFI_HAL_RX_BLOCK_SIZE];

/* ── Forward declarations ───────────────────────────────────────────────── */
static void print_banner(void);
static void print_status(const LIFI_CONFIG_V4 *cfg);

/* ── AMC timing ─────────────────────────────────────────────────────────── */
static uint32_t s_lastAmcUpdateMs = 0;
#define AMC_UPDATE_INTERVAL_MS  100u

/* ══════════════════════════════════════════════════════════════════════════
 * main()
 * ══════════════════════════════════════════════════════════════════════════ */
int main(void)
{
    /* ── Universal HAL Init ── */
    LIFI_HAL_Init();
    LIFI_HAL_UART_Init(115200);

    /* ── Config ── */
    LiFi_Config_V4_Init(&s_cfg);
    LiFi_Config_V4_Validate(&s_cfg);

    /* ── Subsystem init ── */
    RX_DSP_Init(&s_dsp,
                 s_cfg.agcStepSize,
                 s_cfg.agcReference,
                 s_cfg.noiseEstAlpha,
                 s_cfg.envelopeRise,
                 s_cfg.envelopeFall);

    RX_DPLL_Init(&s_dpll,
                  s_cfg.dpllKp,
                  s_cfg.dpllKi,
                  s_cfg.samplesPerBit,
                  (float)(s_cfg.samplesPerBit / 2),
                  s_cfg.dpllLockThreshold,
                  s_cfg.dpllUnlockThreshold);

    RX_MAC_Init(&s_mac, &s_cfg);
    RX_AMC_Init(&s_amc, &s_cfg);

    /* Diagnostics: text mode, print every 2 seconds */
    RX_Diag_Init(&s_diag, DIAG_FORMAT_TEXT, 2000u);

    /* ── Hardware ── */
    RX_HW_Init(s_cfg.adcRate);
    RX_HW_Start();

    /* ── Banner ── */
    print_banner();
    print_status(&s_cfg);

    /* ══════════════════════════════════════════════════════════════════
     * Main loop
     * ══════════════════════════════════════════════════════════════════ */
    while (1) {
        /* ── a. New ADC block ready ─────────────────────────────────── */
        if (RX_HW_GetSamples(s_adcSamples)) {

            /* ── b. DSP front-end ───────────────────────────────────── */
            RX_DSP_Process(&s_dsp, s_adcSamples, LIFI_HAL_RX_BLOCK_SIZE, s_dspOut);

            /* ── c. DPLL → d. MAC: sample by sample ─────────────────── */
            for (uint16_t i = 0; i < LIFI_HAL_RX_BLOCK_SIZE; i++) {
                uint8_t bitOut = 0, bitReady = 0;
                RX_DPLL_Feed(&s_dpll, s_dspOut[i], &bitOut, &bitReady);

                if (bitReady) {
                    RX_MAC_FeedBit(&s_mac, bitOut);
                }
            }
        }

        /* ── e. Message ready ───────────────────────────────────────── */
        if (RX_MAC_MessageReady(&s_mac)) {
            static uint8_t msgBuf[RX_MAC_MSG_BUF_SIZE + 1];
            uint16_t msgLen = RX_MAC_ReadMessage(&s_mac, msgBuf, RX_MAC_MSG_BUF_SIZE);
            if (msgLen > 0) {
                msgBuf[msgLen] = '\0';
                LIFI_HAL_UART_Print("[RX] MSG: ");
                LIFI_HAL_UART_Print((char*)msgBuf);
                LIFI_HAL_UART_Print("\r\n");

                /* Print frame stats */
                RX_MAC_PrintStats(&s_mac);
            }
        }

        /* ── f. AMC update (10 Hz) ──────────────────────────────────── */
        uint32_t now = LIFI_HAL_GetTickMs();
        if (s_cfg.amcEnabled && (now - s_lastAmcUpdateMs >= AMC_UPDATE_INTERVAL_MS)) {
            s_lastAmcUpdateMs = now;

            if (RX_AMC_Update(&s_amc, s_dsp.snrDb)) {
                /* Mode changed — reconfigure demodulator */
                RX_Demod_Reconfigure(&s_mac.demodCtx,
                                      RX_AMC_GetMod(&s_amc),
                                      RX_AMC_GetEnc(&s_amc),
                                      RX_AMC_GetFec(&s_amc),
                                      s_cfg.interleaveEnabled);

                char buf[96];
                snprintf(buf, sizeof(buf), "[AMC] → Mode %u: %s\r\n",
                         RX_AMC_GetModeIdx(&s_amc), RX_AMC_GetModeName(&s_amc));
                LIFI_HAL_UART_Print(buf);
            }
        }

        /* ── g. Diagnostics tick ───────────────────────────────────── */
        RX_Diag_Tick(&s_diag, &s_dsp, &s_dpll, &s_mac, &s_amc);
    }
}

/* ══════════════════════════════════════════════════════════════════════════
 * Utilities
 * ══════════════════════════════════════════════════════════════════════════ */
static void print_banner(void)
{
    LIFI_HAL_UART_Print("\r\n");
    LIFI_HAL_UART_Print("╔══════════════════════════════════════════════╗\r\n");
    LIFI_HAL_UART_Print("║     OptiLink LiFi Modem v4.0 — RX Node       ║\r\n");
    LIFI_HAL_UART_Print("║          [ Universal HAL Version ]           ║\r\n");
    LIFI_HAL_UART_Print("╚══════════════════════════════════════════════╝\r\n\r\n");
    LIFI_HAL_UART_Print("Gardner TED DPLL | AGC | AMC | Multi-FEC\r\n\r\n");
}

static void print_status(const LIFI_CONFIG_V4 *cfg)
{
    static const char *modNames[] = {"OOK","2-PPM","4-PPM","VPPM","Manchester-OOK"};
    static const char *encNames[] = {"NRZ","NRZ-I","Manchester","Diff-Manchester","4B5B","8B10B"};
    static const char *fecNames[] = {"None","Hamming(7,4)","RS(15,11)","Conv+Viterbi"};

    char buf[128];
    LIFI_HAL_UART_Print("[CONFIG] ────────────────────────────────\r\n");
    snprintf(buf, sizeof(buf), "  Bitrate     : %lu bps\r\n", (unsigned long)cfg->bitrate);
    LIFI_HAL_UART_Print(buf);
    snprintf(buf, sizeof(buf), "  Modulation  : %s\r\n", modNames[cfg->modulation]);
    LIFI_HAL_UART_Print(buf);
    snprintf(buf, sizeof(buf), "  Encoding    : %s\r\n", encNames[cfg->encoding]);
    LIFI_HAL_UART_Print(buf);
    snprintf(buf, sizeof(buf), "  FEC         : %s\r\n", fecNames[cfg->fec]);
    LIFI_HAL_UART_Print(buf);
    snprintf(buf, sizeof(buf), "  AMC         : %s\r\n", cfg->amcEnabled ? "ON" : "OFF");
    LIFI_HAL_UART_Print(buf);
    snprintf(buf, sizeof(buf), "  DPLL Kp/Ki  : %.4f / %.6f\r\n", cfg->dpllKp, cfg->dpllKi);
    LIFI_HAL_UART_Print(buf);
    LIFI_HAL_UART_Print("[CONFIG] ────────────────────────────────\r\n\r\n");
}
