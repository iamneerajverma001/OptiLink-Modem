/**
 * @file    lifi_frame.h
 * @brief   OptiLink v4 — Frame builder and parser (3 framing modes).
 *
 * Mode A (Fixed):    Preamble + Sync + Hdr + Seq + Payload + CRC-16
 * Mode B (Variable): Flag + Sync + Hdr16 + Len16 + Payload + CRC-32 + Flag
 * Mode C (TLV):      Preamble + Sync + TLV chain + END marker
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#ifndef LIFI_FRAME_H
#define LIFI_FRAME_H

#include <stdint.h>
#include "lifi_protocol.h"

/* ── Maximum frame buffer size ─────────────────────────────────────────── */
#define LIFI_FRAME_MAX_SIZE     1280u

/* ── Frame build result ────────────────────────────────────────────────── */
typedef struct {
    uint16_t totalBits;     /**< Total frame size in bits                  */
    uint16_t totalBytes;    /**< Total frame size in bytes (for byte-level)*/
    uint8_t  success;       /**< 1 if frame built successfully             */
} LIFI_FRAME_RESULT;

/* ── Frame parse result ────────────────────────────────────────────────── */
typedef struct {
    uint8_t  modulation;    /**< Modulation from header                    */
    uint8_t  encoding;      /**< Encoding from header                      */
    uint8_t  fec;           /**< FEC from header                           */
    uint8_t  seqNum;        /**< Sequence number                           */
    uint16_t payloadLen;    /**< Payload length in bytes                   */
    const uint8_t *payload; /**< Pointer to start of payload in input buf  */
    uint8_t  crcValid;      /**< 1 if CRC matches                         */
} LIFI_FRAME_PARSED;

/**
 * @brief  Build a Mode A (Fixed) frame.
 *
 * Frame layout:
 *   [Preamble 32b][Sync 32b][Hdr 8b][Seq 8b][Payload 0-248B][CRC-16 16b]
 *
 * @param  payload      Payload data bytes.
 * @param  payloadLen   Number of payload bytes (0–248).
 * @param  seqNum       Sequence number for this fragment.
 * @param  mod          Modulation enum.
 * @param  enc          Encoding enum.
 * @param  fec          FEC enum.
 * @param  syncWord     32-bit sync word.
 * @param  frameOut     Output byte buffer (caller allocates).
 * @param  maxBytes     Size of frameOut buffer.
 * @return Frame result with total size.
 */
LIFI_FRAME_RESULT LiFi_Frame_BuildFixed(const uint8_t *payload, uint16_t payloadLen,
                                         uint8_t seqNum,
                                         uint8_t mod, uint8_t enc, uint8_t fec,
                                         uint32_t syncWord,
                                         uint8_t *frameOut, uint16_t maxBytes);

/**
 * @brief  Parse a Mode A (Fixed) frame.
 *
 * @param  frameIn      Input frame bytes (starting after sync detection).
 * @param  frameLen     Length of frame data.
 * @return Parsed frame structure.
 */
LIFI_FRAME_PARSED LiFi_Frame_ParseFixed(const uint8_t *frameIn, uint16_t frameLen);

/**
 * @brief  Build a Mode B (Variable/HDLC) frame with byte-stuffing.
 *
 * Frame layout:
 *   [0x7E][Sync 32b][Hdr 16b][Len 16b][Payload 0-1024B][CRC-32 32b][0x7E]
 *
 * Byte stuffing: 0x7E → 0x7D 0x5E, 0x7D → 0x7D 0x5D
 */
LIFI_FRAME_RESULT LiFi_Frame_BuildVariable(const uint8_t *payload, uint16_t payloadLen,
                                             uint8_t mod, uint8_t enc, uint8_t fec,
                                             uint32_t syncWord,
                                             uint8_t *frameOut, uint16_t maxBytes);

/**
 * @brief  Parse a Mode B (Variable) frame.
 */
LIFI_FRAME_PARSED LiFi_Frame_ParseVariable(const uint8_t *frameIn, uint16_t frameLen);

/**
 * @brief  Build a Mode C (TLV-chained) frame.
 *
 * Appends data as a TLV entry: [Type 4b | Len 12b | Value | CRC-8]
 */
LIFI_FRAME_RESULT LiFi_Frame_BuildTLV(const uint8_t *payload, uint16_t payloadLen,
                                        uint8_t tlvType,
                                        uint32_t syncWord,
                                        uint8_t *frameOut, uint16_t maxBytes);

#endif /* LIFI_FRAME_H */
