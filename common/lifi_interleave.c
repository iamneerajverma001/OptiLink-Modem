/**
 * @file    lifi_interleave.c
 * @brief   OptiLink v4 — Block interleaver / de-interleaver implementation.
 *
 * Mathematical basis:
 *   Interleave(i)   = (i mod C) × R + floor(i / C)
 *   Deinterleave(j) = (j mod R) × C + floor(j / R)
 *
 * Burst protection: a burst of B consecutive errors becomes
 * ceil(B/C) errors per row (codeword). If ceil(B/C) ≤ t, the
 * FEC decoder can fully correct the burst.
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#include "lifi_interleave.h"

uint16_t LiFi_Interleave(const uint8_t *dataIn, uint16_t length,
                          uint8_t rows, uint8_t cols,
                          uint8_t *dataOut)
{
    if (dataIn == 0 || dataOut == 0 || rows == 0 || cols == 0) return 0;

    uint16_t blockSize = (uint16_t)rows * (uint16_t)cols;
    uint16_t outIdx = 0;

    /* Process complete blocks */
    uint16_t fullBlocks = length / blockSize;
    uint16_t remainder  = length % blockSize;

    for (uint16_t blk = 0; blk < fullBlocks; blk++) {
        uint16_t base = blk * blockSize;
        /* Read column-by-column from the row-by-row written data */
        for (uint8_t c = 0; c < cols; c++) {
            for (uint8_t r = 0; r < rows; r++) {
                uint16_t srcIdx = base + (uint16_t)r * cols + c;
                dataOut[outIdx++] = dataIn[srcIdx];
            }
        }
    }

    /* Handle remainder (pad with zeros to fill the block, then discard) */
    if (remainder > 0) {
        uint16_t base = fullBlocks * blockSize;
        for (uint8_t c = 0; c < cols; c++) {
            for (uint8_t r = 0; r < rows; r++) {
                uint16_t srcIdx = base + (uint16_t)r * cols + c;
                if (srcIdx < length) {
                    dataOut[outIdx++] = dataIn[srcIdx];
                } else {
                    dataOut[outIdx++] = 0;   /* Zero-pad */
                }
            }
        }
    }

    return outIdx;
}

uint16_t LiFi_Deinterleave(const uint8_t *dataIn, uint16_t length,
                             uint8_t rows, uint8_t cols,
                             uint8_t *dataOut)
{
    if (dataIn == 0 || dataOut == 0 || rows == 0 || cols == 0) return 0;

    uint16_t blockSize = (uint16_t)rows * (uint16_t)cols;
    uint16_t outIdx = 0;

    uint16_t fullBlocks = length / blockSize;
    uint16_t remainder  = length % blockSize;

    for (uint16_t blk = 0; blk < fullBlocks; blk++) {
        uint16_t base = blk * blockSize;
        /* Read row-by-row from the column-by-column written data */
        for (uint8_t r = 0; r < rows; r++) {
            for (uint8_t c = 0; c < cols; c++) {
                uint16_t srcIdx = base + (uint16_t)c * rows + r;
                dataOut[outIdx++] = dataIn[srcIdx];
            }
        }
    }

    if (remainder > 0) {
        uint16_t base = fullBlocks * blockSize;
        for (uint8_t r = 0; r < rows; r++) {
            for (uint8_t c = 0; c < cols; c++) {
                uint16_t srcIdx = base + (uint16_t)c * rows + r;
                if (srcIdx < length) {
                    dataOut[outIdx++] = dataIn[srcIdx];
                } else {
                    dataOut[outIdx++] = 0;
                }
            }
        }
    }

    return outIdx;
}
