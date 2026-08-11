/**
 * @file    rx_mac.c
 * @brief   OptiLink v4 RX — MAC / Frame reassembly implementation.
 *
 * State machine flow:
 *   WAIT_PREAMBLE  → (preamble pattern detected)  → WAIT_SYNC
 *   WAIT_SYNC      → (sync word detected)         → COLLECT_HEADER
 *   COLLECT_HEADER → (enough bits for header)     → COLLECT_PAYLOAD
 *   COLLECT_PAYLOAD→ (payloadLen bits received)   → DECODE_FRAME
 *   DECODE_FRAME   → (CRC OK, defrag done)        → MSG_READY
 *   MSG_READY      → (caller reads message)       → WAIT_PREAMBLE
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#include "rx_mac.h"
#include "lifi_crc.h"
#include "lifi_fec.h"
#include <string.h>
#include <stdio.h>
#include "lifi_hal.h"

/* Bits needed for the fixed-frame header after sync:
 * Hdr(8) + Seq(8) + PayLen(8) = 24 bits */
#define HEADER_BITS     24u
/* CRC-16 trailer = 16 bits */
#define CRC16_BITS      16u

/* Preamble detection: count alternating bits (1010...) */
#define PREAMBLE_MIN_BITS   20u

/* Forward declarations */
static void process_collected_frame(RX_MAC_CTX *ctx);
static void reset_frame_collection(RX_MAC_CTX *ctx);

/* No platform UART handle needed — use lifi_hal.h */

/* ══════════════════════════════════════════════════════════════════════════
 * Init / Reset
 * ══════════════════════════════════════════════════════════════════════════ */
void RX_MAC_Init(RX_MAC_CTX *ctx, const LIFI_CONFIG_V4 *cfg)
{
    if (ctx == 0 || cfg == 0) return;
    memset(ctx, 0, sizeof(*ctx));

    ctx->state = RX_MAC_WAIT_PREAMBLE;

    RX_Sync_Init(&ctx->syncCtx, cfg->syncWord, cfg->syncCorrThreshold, 1);
    RX_Demod_Init(&ctx->demodCtx, cfg);

    RX_DPLL_Init(&ctx->dpllCtx,
                  cfg->dpllKp, cfg->dpllKi,
                  cfg->samplesPerBit,
                  (float)(cfg->samplesPerBit / 2),
                  cfg->dpllLockThreshold, cfg->dpllUnlockThreshold);
}

void RX_MAC_Reset(RX_MAC_CTX *ctx)
{
    if (ctx == 0) return;
    ctx->state = RX_MAC_WAIT_PREAMBLE;
    RX_Sync_Reset(&ctx->syncCtx);
    RX_Demod_Reset(&ctx->demodCtx);
    RX_DPLL_Reset(&ctx->dpllCtx);
    reset_frame_collection(ctx);
}

static void reset_frame_collection(RX_MAC_CTX *ctx)
{
    ctx->frameBufIdx       = 0;
    ctx->expectedPayloadLen = 0;
    memset(ctx->frameBuf, 0, sizeof(ctx->frameBuf));
    RX_Demod_Reset(&ctx->demodCtx);
}

/* ══════════════════════════════════════════════════════════════════════════
 * Bit-level state machine
 * ══════════════════════════════════════════════════════════════════════════ */

/* Preamble counter: count alternating transitions */
static uint8_t s_prevBit = 0xFF;
static uint16_t s_preambleCtr = 0;
static uint16_t s_headerBitCtr = 0;
static uint8_t  s_headerBits[HEADER_BITS];
static uint16_t s_payloadBitCtr = 0;
static uint16_t s_payloadBitsNeeded = 0;

void RX_MAC_FeedBit(RX_MAC_CTX *ctx, uint8_t bit)
{
    if (ctx == 0) return;

    switch (ctx->state) {

        /* ── WAIT_PREAMBLE ──────────────────────────────────────── */
        case RX_MAC_WAIT_PREAMBLE:
            if (s_prevBit == 0xFF) {
                s_prevBit = bit;
                s_preambleCtr = 1;
                break;
            }
            if (bit != s_prevBit) {
                /* Alternating bit = preamble */
                s_preambleCtr++;
                if (s_preambleCtr >= PREAMBLE_MIN_BITS) {
                    ctx->state = RX_MAC_WAIT_SYNC;
                    RX_Sync_Reset(&ctx->syncCtx);
                }
            } else {
                /* Preamble broken — keep counting but reset */
                s_preambleCtr = 1;
            }
            s_prevBit = bit;
            break;

        /* ── WAIT_SYNC ──────────────────────────────────────────── */
        case RX_MAC_WAIT_SYNC:
            if (RX_Sync_Feed(&ctx->syncCtx, bit)) {
                ctx->state    = RX_MAC_COLLECT_HEADER;
                s_headerBitCtr = 0;
                s_preambleCtr  = 0;
                s_prevBit      = 0xFF;
            }
            break;

        /* ── COLLECT_HEADER: 24 bits ──────────────────────────── */
        case RX_MAC_COLLECT_HEADER:
            if (s_headerBitCtr < HEADER_BITS) {
                s_headerBits[s_headerBitCtr++] = bit;
            }
            if (s_headerBitCtr >= HEADER_BITS) {
                /* Decode header */
                uint8_t hdrByte = 0;
                for (int b = 0; b < 8; b++) hdrByte = (hdrByte << 1) | s_headerBits[b];
                uint8_t seqByte = 0;
                for (int b = 8; b < 16; b++) seqByte = (seqByte << 1) | s_headerBits[b];
                uint8_t lenByte = 0;
                for (int b = 16; b < 24; b++) lenByte = (lenByte << 1) | s_headerBits[b];

                /* ── SIMPLEX AMC AGREEMENT ─────────────────────────────────
                 * TX stamped mod/enc/fec into the header byte.
                 * RX unpacks them NOW and reconfigures before decoding payload.
                 * No back-channel needed — TX decides, RX follows every frame.
                 * ─────────────────────────────────────────────────────────── */
                uint8_t rxMod = LiFi_Protocol_GetMod(hdrByte);
                uint8_t rxEnc = LiFi_Protocol_GetEnc(hdrByte);
                uint8_t rxFec = LiFi_Protocol_GetFec(hdrByte);
                RX_Demod_Reconfigure(&ctx->demodCtx, rxMod, rxEnc, rxFec,
                                      ctx->demodCtx.interleaveEnabled);

                ctx->lastSeqNum           = seqByte;
                ctx->expectedPayloadLen   = lenByte;
                
                uint16_t dataBytes = lenByte + 2u; /* payload + 2 bytes CRC */
                uint16_t dataBits = dataBytes * 8u;
                /* 1. Calculate FEC expansion (using bits!) */
                uint16_t fecBits = LiFi_FEC_GetCodedSize(rxFec, dataBits);
                uint16_t fecBytes = (fecBits + 7) / 8;
                /* 2. Calculate Line Codec expansion */
                s_payloadBitsNeeded       = LiFi_LineCodec_GetEncodedBitCount(rxEnc, fecBytes);
                
                s_payloadBitCtr           = 0;
                ctx->state                = RX_MAC_COLLECT_PAYLOAD;
                RX_Demod_Reset(&ctx->demodCtx);
            }
            break;

        /* ── COLLECT_PAYLOAD ──────────────────────────────────── */
        case RX_MAC_COLLECT_PAYLOAD:
            RX_Demod_AccumulateBit(&ctx->demodCtx, bit);
            s_payloadBitCtr++;

            if (s_payloadBitCtr >= s_payloadBitsNeeded) {
                ctx->state = RX_MAC_DECODE_FRAME;
                process_collected_frame(ctx);
            }
            break;

        /* ── MSG_READY: wait for caller to read ──────────────── */
        case RX_MAC_MSG_READY:
            /* Don't consume bits until message is read */
            break;

        /* ── ERROR: wait for reset ───────────────────────────── */
        case RX_MAC_ERROR:
        default:
            break;
    }
}

/* ══════════════════════════════════════════════════════════════════════════
 * Frame decode and reassembly
 * ══════════════════════════════════════════════════════════════════════════ */
static void process_collected_frame(RX_MAC_CTX *ctx)
{
    static uint8_t decodedBuf[RX_MAC_MSG_BUF_SIZE];
    uint16_t corr = 0;

    uint16_t decodedLen = RX_Demod_Flush(&ctx->demodCtx,
                                          decodedBuf, RX_MAC_MSG_BUF_SIZE,
                                          &corr);
    ctx->lastFecCorrections = corr;
    ctx->framesReceived++;

    if (decodedLen < 2u) {
        ctx->framesCrcFail++;
        ctx->state = RX_MAC_ERROR;
        return;
    }

    /* Last 2 bytes are CRC-16 of payload */
    uint16_t payloadLen = decodedLen - 2u;
    uint16_t rxCrc  = ((uint16_t)decodedBuf[payloadLen] << 8) | decodedBuf[payloadLen + 1];
    
    /* Reconstruct the header for CRC calculation (matches LiFi_Frame_BuildFixed) */
    uint8_t crcBuf[RX_MAC_MSG_BUF_SIZE + 8];
    uint16_t crcIdx = 0;
    uint32_t syncWord = ctx->syncCtx.syncWord;
    crcBuf[crcIdx++] = (uint8_t)(syncWord >> 24);
    crcBuf[crcIdx++] = (uint8_t)(syncWord >> 16);
    crcBuf[crcIdx++] = (uint8_t)(syncWord >> 8);
    crcBuf[crcIdx++] = (uint8_t)(syncWord);
    
    uint8_t hdrByte = 0, seqByte = 0, lenByte = 0;
    for (int b = 0; b < 8; b++) hdrByte = (hdrByte << 1) | s_headerBits[b];
    for (int b = 8; b < 16; b++) seqByte = (seqByte << 1) | s_headerBits[b];
    for (int b = 16; b < 24; b++) lenByte = (lenByte << 1) | s_headerBits[b];
    crcBuf[crcIdx++] = hdrByte;
    crcBuf[crcIdx++] = seqByte;
    crcBuf[crcIdx++] = lenByte;
    
    memcpy(&crcBuf[crcIdx], decodedBuf, payloadLen);
    crcIdx += payloadLen;
    
    uint16_t calcCrc = LiFi_CRC16(crcBuf, crcIdx);

    if (rxCrc != calcCrc) {
        printf("[RX_MAC] CRC Fail! expected 0x%04X, got 0x%04X. Payload length %u\n", calcCrc, rxCrc, payloadLen);
        printf("[RX_MAC] Received bytes: ");
        for (uint16_t i = 0; i < decodedLen; i++) {
            printf("%02X ", decodedBuf[i]);
        }
        printf("\n");
        ctx->framesCrcFail++;
        ctx->state = RX_MAC_ERROR;
        return;
    }

    ctx->framesOk++;

    /* Append payload to message buffer (fragment reassembly) */
    if (ctx->msgLen + payloadLen <= RX_MAC_MSG_BUF_SIZE) {
        memcpy(&ctx->msgBuf[ctx->msgLen], decodedBuf, payloadLen);
        ctx->msgLen += payloadLen;
        ctx->bytesReceived += payloadLen;
    }

    ctx->fragmentCount++;

    /* Check if last fragment (isLast bit is tracked via seqNum rollover or
     * a special marker; for now, any new seq 0 = start of new message) */
    ctx->state = RX_MAC_MSG_READY;
}

/* ══════════════════════════════════════════════════════════════════════════
 * Application interface
 * ══════════════════════════════════════════════════════════════════════════ */
uint8_t RX_MAC_MessageReady(const RX_MAC_CTX *ctx)
{
    return (ctx != 0 && ctx->state == RX_MAC_MSG_READY) ? 1u : 0u;
}

uint16_t RX_MAC_ReadMessage(RX_MAC_CTX *ctx, uint8_t *buf, uint16_t maxLen)
{
    if (ctx == 0 || buf == 0 || ctx->state != RX_MAC_MSG_READY) return 0;

    uint16_t n = (ctx->msgLen < maxLen) ? ctx->msgLen : maxLen;
    memcpy(buf, ctx->msgBuf, n);

    /* Clear and reset for next message */
    ctx->msgLen       = 0;
    ctx->fragmentCount = 0;
    ctx->state        = RX_MAC_WAIT_PREAMBLE;
    s_prevBit         = 0xFF;
    s_preambleCtr     = 0;
    RX_Sync_Reset(&ctx->syncCtx);

    return n;
}

void RX_MAC_PrintStats(const RX_MAC_CTX *ctx)
{
    char buf[128];
    snprintf(buf, sizeof(buf), "[MAC] Rcvd:%lu OK:%lu CRC_Fail:%lu Bytes:%lu FEC_Corr:%u\r\n",
             (unsigned long)ctx->framesReceived,
             (unsigned long)ctx->framesOk,
             (unsigned long)ctx->framesCrcFail,
             (unsigned long)ctx->bytesReceived,
             ctx->lastFecCorrections);
    LIFI_HAL_UART_Print(buf);
}
