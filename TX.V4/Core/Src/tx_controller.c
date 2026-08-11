/**
 * @file    tx_controller.c
 * @brief   OptiLink v4 TX — Full pipeline orchestrator implementation.
 *
 * Pipeline stages executed per Send() call:
 *   1. Fragment message into chunks
 *   2. FEC encode chunk bits
 *   3. Block interleave (if enabled)
 *   4. Line encode (NRZ / Manchester / 4B5B / 8B10B ...)
 *   5. Modulate (OOK / PPM / VPPM ...)
 *   6. Build frame (Mode A / B / C)
 *   7. Load symbol buffer for hardware output
 *
 * TX_Controller_Tick() is called every time TX_HW_BitClockFired() returns 1.
 * It emits exactly ONE symbol per call — guaranteed O(1) execution time.
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#include "tx_controller.h"
#include "tx_fragment.h"
#include "tx_hw.h"
#include "lifi_protocol.h"
#include "lifi_crc.h"
#include "lifi_fec.h"
#include "lifi_interleave.h"
#include "lifi_line_codec.h"
#include "lifi_modulation.h"
#include "lifi_frame.h"
#include <string.h>

/* ── Buffer sizes ────────────────────────────────────────────────────────── */
#define TX_SYMBOL_BUF_SIZE  8192u   /* Max symbols per frame (~8192 bits)    */
#define TX_BYTE_BUF_SIZE    2048u   /* Intermediate byte buffer              */
#define TX_BIT_BUF_SIZE     4096u   /* Intermediate bit buffer               */

/* ── Module state ─────────────────────────────────────────────────────────  */
static TX_CTRL_STATE  s_state;
static LIFI_CONFIG_V4 s_cfg;
static TX_FRAG_CTX    s_fragCtx;

/* Symbol buffer loaded with the complete current frame's bit stream */
static uint8_t s_symbolBuf[TX_SYMBOL_BUF_SIZE];

/* Working buffers for pipeline stages */
static uint8_t s_fecBuf[TX_BIT_BUF_SIZE];
static uint8_t s_ileaveBuf[TX_BIT_BUF_SIZE];
static uint8_t s_encBuf[TX_BIT_BUF_SIZE];
static uint8_t s_modBuf[TX_SYMBOL_BUF_SIZE];
static uint8_t s_frameBuf[TX_BYTE_BUF_SIZE];

/* Codec contexts */
static LIFI_LINE_CODEC_CTX s_lineCtx;
static LIFI_MOD_CTX        s_modCtx;

/* ══════════════════════════════════════════════════════════════════════════
 * Internal: build and load a single chunk frame into s_symbolBuf
 * ══════════════════════════════════════════════════════════════════════════ */
static uint8_t build_chunk_frame(const TX_CHUNK *chunk)
{
    /* ── Stage 1: Build Unencoded Inner Payload (Data + CRC) ── */
    if (chunk->len + 2 > TX_BIT_BUF_SIZE / 8u) return 0;
    
    /* Reconstruct Header to calculate CRC */
    uint8_t hdrByte = LiFi_Protocol_PackHeader(s_cfg.modulation, 
                                                s_cfg.encoding,
                                                s_cfg.fec);
    uint8_t seqByte = chunk->seqNum;
    uint8_t lenByte = (uint8_t)(chunk->len & 0xFFu);

    uint8_t crcBuf[TX_BYTE_BUF_SIZE];
    uint16_t crcIdx = 0;
    crcBuf[crcIdx++] = (uint8_t)(s_cfg.syncWord >> 24);
    crcBuf[crcIdx++] = (uint8_t)(s_cfg.syncWord >> 16);
    crcBuf[crcIdx++] = (uint8_t)(s_cfg.syncWord >> 8);
    crcBuf[crcIdx++] = (uint8_t)(s_cfg.syncWord);
    crcBuf[crcIdx++] = hdrByte;
    crcBuf[crcIdx++] = seqByte;
    crcBuf[crcIdx++] = lenByte;
    memcpy(&crcBuf[crcIdx], chunk->data, chunk->len);
    crcIdx += chunk->len;

    uint16_t crc16 = LiFi_CRC16(crcBuf, crcIdx);

    uint8_t innerPayload[TX_BYTE_BUF_SIZE];
    memcpy(innerPayload, chunk->data, chunk->len);
    innerPayload[chunk->len] = (uint8_t)(crc16 >> 8);
    innerPayload[chunk->len + 1] = (uint8_t)(crc16 & 0xFF);
    uint16_t innerLen = chunk->len + 2;

    /* Expand inner payload to bits */
    uint8_t dataBits[TX_BIT_BUF_SIZE];
    uint16_t numDataBits = 0;
    for (uint16_t i = 0; i < innerLen; i++) {
        for (int b = 7; b >= 0; b--) {
            dataBits[numDataBits++] = (innerPayload[i] >> b) & 1u;
        }
    }

    /* ── Stage 2: FEC Encode ── */
    uint16_t fecBits = LiFi_FEC_Encode(s_cfg.fec, dataBits, numDataBits,
                                         s_fecBuf, TX_BIT_BUF_SIZE);
    if (fecBits == 0) fecBits = numDataBits, memcpy(s_fecBuf, dataBits, numDataBits);

    /* ── Stage 3: Interleave (if enabled) ── */
    uint16_t ileaveBits = fecBits;
    const uint8_t *fecSrc = s_fecBuf;
    if (s_cfg.interleaveEnabled) {
        ileaveBits = LiFi_Interleave(s_fecBuf, fecBits,
                                      s_cfg.interleaveRows,
                                      s_cfg.interleaveCols,
                                      s_ileaveBuf);
        fecSrc = s_ileaveBuf;
    } else {
        memcpy(s_ileaveBuf, s_fecBuf, fecBits);
        fecSrc = s_ileaveBuf;
    }

    /* ── Stage 4: Line Encode (bit array → channel bits) ── */
    LiFi_LineCodec_Init(&s_lineCtx, s_cfg.encoding);
    /* Pack FEC bits into bytes for line codec input */
    uint8_t packedBytes[(TX_BIT_BUF_SIZE / 8) + 1];
    uint16_t numBytes = 0;
    for (uint16_t i = 0; i < ileaveBits; i += 8) {
        uint8_t b = 0;
        for (int bit = 0; bit < 8; bit++) {
            if (i + bit < ileaveBits) {
                b = (b << 1) | (fecSrc[i + bit] & 1u);
            } else {
                b = (b << 1);
            }
        }
        packedBytes[numBytes++] = b;
    }
    uint16_t encBits = LiFi_LineCodec_Encode(&s_lineCtx, packedBytes, numBytes,
                                     s_encBuf, TX_BIT_BUF_SIZE);

    /* ── Stage 5: Modulate (channel bits → symbols) ── */
    LiFi_Mod_Init(&s_modCtx, s_cfg.modulation,
                   s_cfg.dimmingRatio, s_cfg.samplesPerBit);
    uint16_t numSymbols = LiFi_Mod_Modulate(&s_modCtx,
                                              s_encBuf, encBits,
                                              s_modBuf, TX_SYMBOL_BUF_SIZE);

    /* ── Stage 6 & 7: Assemble Final Symbol Stream ── */
    uint16_t totalBits = 0;
    /* Preamble: 32 alternating 1010... bits */
    uint32_t preamble = 0xAAAAAAAAu;
    for (int i = 31; i >= 0 && totalBits < TX_SYMBOL_BUF_SIZE; i--) {
        s_symbolBuf[totalBits++] = (preamble >> i) & 1u;
    }
    /* Sync Word */
    for (int i = 31; i >= 0 && totalBits < TX_SYMBOL_BUF_SIZE; i--) {
        s_symbolBuf[totalBits++] = (s_cfg.syncWord >> i) & 1u;
    }
    /* Header (1 byte) */
    for (int i = 7; i >= 0 && totalBits < TX_SYMBOL_BUF_SIZE; i--) {
        s_symbolBuf[totalBits++] = (hdrByte >> i) & 1u;
    }
    /* Sequence (1 byte) */
    for (int i = 7; i >= 0 && totalBits < TX_SYMBOL_BUF_SIZE; i--) {
        s_symbolBuf[totalBits++] = (seqByte >> i) & 1u;
    }
    /* Payload Length (1 byte) */
    for (int i = 7; i >= 0 && totalBits < TX_SYMBOL_BUF_SIZE; i--) {
        s_symbolBuf[totalBits++] = (lenByte >> i) & 1u;
    }
    
    /* Append encoded symbols (Payload + CRC) */
    for (uint16_t i = 0; i < numSymbols && totalBits < TX_SYMBOL_BUF_SIZE; i++) {
        s_symbolBuf[totalBits++] = s_modBuf[i] & 1u;
    }

    s_state.bitIdx    = 0;
    s_state.totalBits = totalBits;
    return 1;
}

/* ══════════════════════════════════════════════════════════════════════════
 * Public API
 * ══════════════════════════════════════════════════════════════════════════ */

void TX_Controller_Init(const LIFI_CONFIG_V4 *cfg)
{
    memset(&s_state, 0, sizeof(s_state));
    memset(&s_fragCtx, 0, sizeof(s_fragCtx));
    s_cfg   = *cfg;
    s_state.state = TX_STATE_IDLE;

    TX_HW_Init(cfg->bitrate);
}

uint8_t TX_Controller_Send(const uint8_t *msg, uint16_t len)
{
    if (s_state.state != TX_STATE_IDLE) return 0;  /* Busy */
    if (msg == 0 || len == 0 || len > TX_FRAG_MAX_MSG_LEN) return 0;

    /* Fragment the message */
    uint8_t chunks = TX_Fragment_Init(&s_fragCtx, msg, len, s_cfg.maxChunk);
    if (chunks == 0) return 0;

    /* Build first chunk frame immediately */
    const TX_CHUNK *chunk = TX_Fragment_Next(&s_fragCtx);
    if (chunk == 0 || !build_chunk_frame(chunk)) return 0;

    s_state.state            = TX_STATE_PREAMBLE;
    s_state.preambleCounter  = 0;
    s_state.gapCounter       = 0;
    TX_HW_EnableClock();
    return 1;
}

void TX_Controller_Tick(void)
{
    switch (s_state.state) {

        case TX_STATE_SENDING_BITS:
            if (s_state.bitIdx < s_state.totalBits) {
                TX_HW_SetSymbol(s_symbolBuf[s_state.bitIdx++]);
            } else {
                /* Frame done — check for more chunks */
                const TX_CHUNK *nextChunk = TX_Fragment_Next(&s_fragCtx);
                if (nextChunk) {
                    /* Inter-packet gap */
                    TX_HW_SetSymbol(0);
                    s_state.gapCounter = s_cfg.interPacketGapMs *
                                         (s_cfg.bitrate / 1000u);
                    s_state.state = TX_STATE_GAP;
                    /* Pre-build next frame during gap (we have cycles) */
                    build_chunk_frame(nextChunk);
                } else {
                    /* All done */
                    TX_HW_SetSymbol(0);
                    TX_HW_DisableClock();
                    s_state.state = TX_STATE_DONE;
                    s_state.packetsSent++;
                }
            }
            break;

        case TX_STATE_GAP:
            if (s_state.gapCounter > 0) {
                s_state.gapCounter--;
            } else {
                /* Start sending pre-built next frame */
                s_state.bitIdx = 0;
                s_state.state  = TX_STATE_SENDING_BITS;
            }
            break;

        case TX_STATE_PREAMBLE:
            /* Preamble is included in s_symbolBuf — go straight to sending */
            s_state.bitIdx = 0;
            s_state.state  = TX_STATE_SENDING_BITS;
            break;

        case TX_STATE_DONE:
            s_state.state = TX_STATE_IDLE;
            break;

        case TX_STATE_IDLE:
        case TX_STATE_ERROR:
        default:
            break;
    }
}

uint8_t TX_Controller_IsBusy(void)
{
    return (s_state.state != TX_STATE_IDLE && s_state.state != TX_STATE_DONE) ? 1u : 0u;
}

const TX_CTRL_STATE *TX_Controller_GetState(void)
{
    return &s_state;
}

void TX_Controller_SetMode(uint8_t mod, uint8_t enc, uint8_t fec)
{
    /* Update live config — takes effect on the NEXT frame build.
     * RX reads mod/enc/fec from the header byte of each received frame
     * and calls RX_Demod_Reconfigure() before decoding the payload.
     * This is the simplex AMC agreement mechanism: no back-channel needed. */
    s_cfg.modulation = mod;
    s_cfg.encoding   = enc;
    s_cfg.fec        = fec;
}
