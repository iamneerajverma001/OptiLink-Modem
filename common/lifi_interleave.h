/**
 * @file    lifi_interleave.h
 * @brief   OptiLink v4 — Block interleaver / de-interleaver.
 *
 * Transforms burst errors into random errors that FEC can correct.
 * Write row-by-row, read column-by-column (and vice versa for de-interleave).
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#ifndef LIFI_INTERLEAVE_H
#define LIFI_INTERLEAVE_H

#include <stdint.h>

/**
 * @brief  Block interleave a data buffer.
 *
 * Writes data into an R×C matrix row-by-row, reads column-by-column.
 * A burst of B consecutive errors becomes ceil(B/C) errors per row.
 *
 * @param  dataIn   Input data buffer.
 * @param  length   Number of data units (bits or symbols).
 * @param  rows     R = number of FEC codewords per block.
 * @param  cols     C = FEC codeword length.
 * @param  dataOut  Output interleaved buffer (must be >= length).
 * @return Number of units written to dataOut.
 */
uint16_t LiFi_Interleave(const uint8_t *dataIn, uint16_t length,
                          uint8_t rows, uint8_t cols,
                          uint8_t *dataOut);

/**
 * @brief  Block de-interleave a received buffer.
 *
 * Inverse of LiFi_Interleave: writes column-by-column, reads row-by-row.
 *
 * @param  dataIn   Input interleaved data.
 * @param  length   Number of data units.
 * @param  rows     R (same as used for interleaving).
 * @param  cols     C (same as used for interleaving).
 * @param  dataOut  Output de-interleaved buffer.
 * @return Number of units written.
 */
uint16_t LiFi_Deinterleave(const uint8_t *dataIn, uint16_t length,
                             uint8_t rows, uint8_t cols,
                             uint8_t *dataOut);

#endif /* LIFI_INTERLEAVE_H */
