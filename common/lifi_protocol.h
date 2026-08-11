/**
 * @file    lifi_protocol.h
 * @brief   OptiLink v4 — Shared protocol constants and frame format definitions.
 *
 * This file is the single source of truth for all protocol-level constants
 * shared between the TX and RX firmware.  Both sides MUST include this file
 * to guarantee interoperability.
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#ifndef LIFI_PROTOCOL_H
#define LIFI_PROTOCOL_H

#include <stdint.h>

/* ═══════════════════════════════════════════════════════════════════════════
 * 1. SYNCHRONISATION WORDS
 * ═══════════════════════════════════════════════════════════════════════════ */

/** Primary 32-bit sync word (Barker-like autocorrelation properties). */
#define LIFI_SYNC_WORD              0xA5996A66u

/** Bitwise inverse — used for inverted-polarity detection at the RX. */
#define LIFI_SYNC_WORD_INV          (~LIFI_SYNC_WORD)

/** Sync word length in bits. */
#define LIFI_SYNC_WORD_BITS         32u

/* ═══════════════════════════════════════════════════════════════════════════
 * 2. MODULATION IDENTIFIERS
 * ═══════════════════════════════════════════════════════════════════════════ */

typedef enum {
    LIFI_MOD_OOK             = 0,   /**< On-Off Keying (simplest, bandwidth-efficient)   */
    LIFI_MOD_2PPM            = 1,   /**< 2-Pulse Position Modulation (power-efficient)    */
    LIFI_MOD_4PPM            = 2,   /**< 4-PPM (2 bits/symbol, higher power efficiency)   */
    LIFI_MOD_VPPM            = 3,   /**< Variable PPM (IEEE 802.15.7, dimming support)    */
    LIFI_MOD_MANCHESTER_OOK  = 4,   /**< Manchester-coded OOK (self-clocking, DC-free)    */
    LIFI_MOD_COUNT           = 5
} LIFI_MODULATION;

/* ═══════════════════════════════════════════════════════════════════════════
 * 3. LINE ENCODING IDENTIFIERS
 * ═══════════════════════════════════════════════════════════════════════════ */

typedef enum {
    LIFI_ENC_NRZ             = 0,   /**< Non-Return-to-Zero (no overhead, no DC balance)  */
    LIFI_ENC_NRZ_I           = 1,   /**< NRZ-Inverted (toggle on '1')                     */
    LIFI_ENC_MANCHESTER      = 2,   /**< Manchester (100% overhead, perfect DC balance)    */
    LIFI_ENC_DIFF_MANCHESTER = 3,   /**< Differential Manchester (polarity-independent)    */
    LIFI_ENC_4B5B            = 4,   /**< 4B5B block code (25% overhead, bounded run-len)   */
    LIFI_ENC_8B10B           = 5,   /**< 8B10B block code (25% overhead, strict DC balance)*/
    LIFI_ENC_COUNT           = 6
} LIFI_ENCODING;

/* ═══════════════════════════════════════════════════════════════════════════
 * 4. FEC IDENTIFIERS
 * ═══════════════════════════════════════════════════════════════════════════ */

typedef enum {
    LIFI_FEC_NONE            = 0,   /**< No FEC — raw payload + CRC only                  */
    LIFI_FEC_HAMMING74       = 1,   /**< Hamming(7,4) — corrects 1 bit / 7-bit block      */
    LIFI_FEC_RS1511          = 2,   /**< Reed-Solomon(15,11) over GF(2^4)                  */
    LIFI_FEC_CONV_VITERBI    = 3,   /**< Rate-1/2 K=3 convolutional + Viterbi decoder      */
    LIFI_FEC_COUNT           = 4
} LIFI_FEC_TYPE;

/* ═══════════════════════════════════════════════════════════════════════════
 * 5. FRAMING MODE IDENTIFIERS
 * ═══════════════════════════════════════════════════════════════════════════ */

typedef enum {
    LIFI_FRAME_FIXED         = 0,   /**< Fixed frame: Preamble+Sync+Hdr+Seq+Payload+CRC  */
    LIFI_FRAME_VARIABLE      = 1,   /**< Variable frame: HDLC-style byte-stuffing         */
    LIFI_FRAME_TLV           = 2,   /**< TLV-chained: streaming / multi-field packets      */
    LIFI_FRAME_COUNT         = 3
} LIFI_FRAME_MODE;

/* ═══════════════════════════════════════════════════════════════════════════
 * 6. FRAME FIELD LIMITS
 * ═══════════════════════════════════════════════════════════════════════════ */

#define LIFI_PREAMBLE_BITS_DEFAULT  32u
#define LIFI_MAX_PAYLOAD_FIXED      248u    /**< Mode A: max payload bytes         */
#define LIFI_MAX_PAYLOAD_VARIABLE   1024u   /**< Mode B: max payload bytes         */
#define LIFI_MAX_PAYLOAD_TLV        512u    /**< Mode C: max per-TLV value bytes   */
#define LIFI_MAX_CHUNK_DEFAULT      24u     /**< Default fragment size (bytes)     */

/* ═══════════════════════════════════════════════════════════════════════════
 * 7. FRAME HEADER BIT-FIELD LAYOUT (Mode A — Fixed)
 *
 *    Header byte:  [MOD:3 | ENC:3 | FEC:2]
 *    MOD    = modulation index (0–4)
 *    ENC    = encoding index   (0–5)
 *    FEC    = FEC index        (0–3)
 * ═══════════════════════════════════════════════════════════════════════════ */

#define LIFI_HDR_MOD_SHIFT          5u
#define LIFI_HDR_MOD_MASK           0xE0u
#define LIFI_HDR_ENC_SHIFT          2u
#define LIFI_HDR_ENC_MASK           0x1Cu
#define LIFI_HDR_FEC_SHIFT          0u
#define LIFI_HDR_FEC_MASK           0x03u

/**
 * @brief  Pack a header byte from individual fields.
 */
static inline uint8_t LiFi_Protocol_PackHeader(uint8_t mod, uint8_t enc,
                                                uint8_t fec)
{
    return (uint8_t)(((mod   & 0x07u) << LIFI_HDR_MOD_SHIFT)   |
                     ((enc   & 0x07u) << LIFI_HDR_ENC_SHIFT)   |
                     ((fec   & 0x03u) << LIFI_HDR_FEC_SHIFT));
}

/**
 * @brief  Unpack modulation index from header byte.
 */
static inline uint8_t LiFi_Protocol_GetMod(uint8_t hdr)
{
    return (hdr & LIFI_HDR_MOD_MASK) >> LIFI_HDR_MOD_SHIFT;
}

static inline uint8_t LiFi_Protocol_GetEnc(uint8_t hdr)
{
    return (hdr & LIFI_HDR_ENC_MASK) >> LIFI_HDR_ENC_SHIFT;
}

static inline uint8_t LiFi_Protocol_GetFec(uint8_t hdr)
{
    return (hdr & LIFI_HDR_FEC_MASK) >> LIFI_HDR_FEC_SHIFT;
}

/* ═══════════════════════════════════════════════════════════════════════════
 * 8. HDLC BYTE-STUFFING CONSTANTS (Mode B — Variable)
 * ═══════════════════════════════════════════════════════════════════════════ */

#define LIFI_HDLC_FLAG              0x7Eu
#define LIFI_HDLC_ESCAPE            0x7Du
#define LIFI_HDLC_XOR_BYTE          0x20u

/* ═══════════════════════════════════════════════════════════════════════════
 * 9. TLV TYPE CODES (Mode C — TLV-Chained)
 * ═══════════════════════════════════════════════════════════════════════════ */

#define LIFI_TLV_TYPE_DATA          0x01u
#define LIFI_TLV_TYPE_TELEMETRY     0x02u
#define LIFI_TLV_TYPE_MODE_SWITCH   0x03u
#define LIFI_TLV_TYPE_END           0x00u

/* ═══════════════════════════════════════════════════════════════════════════
 * 10. TELEMETRY PACKET MARKERS (Debug Console)
 * ═══════════════════════════════════════════════════════════════════════════ */

#define LIFI_TELEMETRY_MARKER       0xBEu

#define LIFI_TELEM_LINK_STATUS      0x01u
#define LIFI_TELEM_PACKET_STATS     0x02u
#define LIFI_TELEM_DPLL_STATE       0x03u
#define LIFI_TELEM_EYE_DIAGRAM      0x04u
#define LIFI_TELEM_AMC_EVENT        0x05u
#define LIFI_TELEM_DSP_SNAPSHOT     0x06u

/* ═══════════════════════════════════════════════════════════════════════════
 * 11. AMC MODE TABLE (Default SNR thresholds in dB, ×10 fixed-point)
 * ═══════════════════════════════════════════════════════════════════════════ */

#define LIFI_AMC_MODE_COUNT         5u

#define LIFI_AMC_MODE_EMERGENCY     0u
#define LIFI_AMC_MODE_ROBUST        1u
#define LIFI_AMC_MODE_BALANCED      2u
#define LIFI_AMC_MODE_FAST          3u
#define LIFI_AMC_MODE_MAXIMUM       4u

/* ═══════════════════════════════════════════════════════════════════════════
 * 12. DEFAULT TIMING PARAMETERS
 * ═══════════════════════════════════════════════════════════════════════════ */

#define LIFI_DEFAULT_BITRATE        400u     /**< bits per second            */
#define LIFI_DEFAULT_ADC_RATE       12800u   /**< ADC samples per second     */
#define LIFI_DEFAULT_SPB            32u      /**< samples per bit            */
#define LIFI_DEFAULT_SPHB           16u      /**< samples per half-bit       */

/* ═══════════════════════════════════════════════════════════════════════════
 * 13. CRC POLYNOMIALS
 * ═══════════════════════════════════════════════════════════════════════════ */

#define LIFI_CRC8_POLY              0x07u    /**< CRC-8/CCITT               */
#define LIFI_CRC16_POLY             0x1021u  /**< CRC-16/CCITT (X.25)       */
#define LIFI_CRC32_POLY             0x04C11DB7u /**< CRC-32/ISO 3309        */

#endif /* LIFI_PROTOCOL_H */
