/**
 * @file    rx_mac.h / rx_mac.c
 * @brief   OptiLink v4 RX — MAC / Frame reassembly layer.
 *
 * Receives decoded frames, validates CRC, reassembles fragments,
 * and delivers complete messages to the application layer.
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#ifndef RX_MAC_H
#define RX_MAC_H

#include <stdint.h>
#include "lifi_config.h"
#include "lifi_frame.h"
#include "rx_sync.h"
#include "rx_demod.h"
#include "rx_dpll.h"

#define RX_MAC_MSG_BUF_SIZE     1536u
#define RX_MAC_MAX_FRAGMENTS    64u

typedef enum {
    RX_MAC_WAIT_PREAMBLE  = 0,
    RX_MAC_WAIT_SYNC      = 1,
    RX_MAC_COLLECT_HEADER = 2,
    RX_MAC_COLLECT_PAYLOAD= 3,
    RX_MAC_DECODE_FRAME   = 4,
    RX_MAC_MSG_READY      = 5,
    RX_MAC_ERROR          = 6,
} RX_MAC_STATE;

typedef struct {
    RX_MAC_STATE state;

    /* Fragment reassembly */
    uint8_t  msgBuf[RX_MAC_MSG_BUF_SIZE];
    uint16_t msgLen;
    uint8_t  lastSeqNum;
    uint8_t  fragmentCount;

    /* Stats */
    uint32_t framesReceived;
    uint32_t framesOk;
    uint32_t framesCrcFail;
    uint32_t bytesReceived;
    uint16_t lastFecCorrections;

    /* Frame byte collection */
    uint8_t  frameBuf[LIFI_FRAME_MAX_SIZE];
    uint16_t frameBufIdx;
    uint16_t expectedPayloadLen;

    /* Sub-system contexts */
    RX_SYNC_CTX  syncCtx;
    RX_DEMOD_CTX demodCtx;
    RX_DPLL_CTX  dpllCtx;
} RX_MAC_CTX;

/**
 * @brief  Initialize MAC layer from config.
 */
void RX_MAC_Init(RX_MAC_CTX *ctx, const LIFI_CONFIG_V4 *cfg);

/**
 * @brief  Feed one DPLL-recovered bit into the MAC state machine.
 *         Call this after RX_DPLL_Feed() signals bitReady = 1.
 */
void RX_MAC_FeedBit(RX_MAC_CTX *ctx, uint8_t bit);

/**
 * @brief  Returns 1 if a complete reassembled message is ready to read.
 */
uint8_t RX_MAC_MessageReady(const RX_MAC_CTX *ctx);

/**
 * @brief  Read the complete reassembled message.
 * @param  buf     Output buffer.
 * @param  maxLen  Buffer capacity.
 * @return Number of bytes written. Clears the ready flag.
 */
uint16_t RX_MAC_ReadMessage(RX_MAC_CTX *ctx, uint8_t *buf, uint16_t maxLen);

/**
 * @brief  Reset MAC state machine (call to recover from error state).
 */
void RX_MAC_Reset(RX_MAC_CTX *ctx);

/**
 * @brief  Print stats via UART (for debug/telemetry).
 */
void RX_MAC_PrintStats(const RX_MAC_CTX *ctx);

#endif /* RX_MAC_H */
