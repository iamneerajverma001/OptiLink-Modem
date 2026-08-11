/**
 * @file    tx_fragment.c
 * @brief   OptiLink v4 TX — Fragmentation engine implementation.
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#include "tx_fragment.h"
#include <string.h>

uint8_t TX_Fragment_Init(TX_FRAG_CTX *ctx,
                          const uint8_t *msg, uint16_t msgLen,
                          uint16_t chunkSize)
{
    if (ctx == 0 || msg == 0 || msgLen == 0 || chunkSize == 0) return 0;

    memset(ctx, 0, sizeof(*ctx));
    ctx->currentIdx = 0;

    if (chunkSize > msgLen) chunkSize = msgLen;

    uint8_t count = 0;
    uint16_t offset = 0;

    while (offset < msgLen && count < TX_FRAG_MAX_CHUNKS) {
        uint16_t remaining = msgLen - offset;
        uint16_t thisLen   = (remaining > chunkSize) ? chunkSize : remaining;

        ctx->chunks[count].data   = msg + offset;
        ctx->chunks[count].len    = thisLen;
        ctx->chunks[count].seqNum = count;
        ctx->chunks[count].isLast = (offset + thisLen >= msgLen) ? 1u : 0u;

        offset += thisLen;
        count++;
    }

    ctx->count = count;
    return count;
}

const TX_CHUNK *TX_Fragment_Next(TX_FRAG_CTX *ctx)
{
    if (ctx == 0 || ctx->currentIdx >= ctx->count) return 0;
    return &ctx->chunks[ctx->currentIdx++];
}

uint8_t TX_Fragment_Done(const TX_FRAG_CTX *ctx)
{
    if (ctx == 0) return 1u;
    return (ctx->currentIdx >= ctx->count) ? 1u : 0u;
}

void TX_Fragment_Reset(TX_FRAG_CTX *ctx)
{
    if (ctx) ctx->currentIdx = 0;
}
