/**
 * @file    tx_fragment.h
 * @brief   OptiLink v4 TX — Message fragmentation engine.
 *
 * Breaks large messages into chunks of configurable size,
 * assigns sequence numbers, and emits ready-to-build frame descriptors.
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#ifndef TX_FRAGMENT_H
#define TX_FRAGMENT_H

#include <stdint.h>

#define TX_FRAG_MAX_CHUNKS      64u
#define TX_FRAG_MAX_MSG_LEN     1536u  /* Max input message size */

typedef struct {
    const uint8_t *data;        /**< Pointer into original message  */
    uint16_t       len;         /**< Chunk length in bytes          */
    uint8_t        seqNum;      /**< Fragment sequence number       */
    uint8_t        isLast;      /**< 1 if this is the final chunk   */
} TX_CHUNK;

typedef struct {
    TX_CHUNK chunks[TX_FRAG_MAX_CHUNKS];
    uint8_t  count;
    uint8_t  currentIdx;
} TX_FRAG_CTX;

/**
 * @brief  Fragment a message into chunks.
 * @return Number of chunks created, or 0 on error.
 */
uint8_t TX_Fragment_Init(TX_FRAG_CTX *ctx,
                          const uint8_t *msg, uint16_t msgLen,
                          uint16_t chunkSize);

/**
 * @brief  Get the next pending chunk (advances internal index).
 * @return Pointer to next TX_CHUNK, or NULL if all chunks sent.
 */
const TX_CHUNK *TX_Fragment_Next(TX_FRAG_CTX *ctx);

/**
 * @brief  Returns 1 if all chunks have been dispatched.
 */
uint8_t TX_Fragment_Done(const TX_FRAG_CTX *ctx);

/**
 * @brief  Reset context (start over from first chunk).
 */
void TX_Fragment_Reset(TX_FRAG_CTX *ctx);

#endif /* TX_FRAGMENT_H */
