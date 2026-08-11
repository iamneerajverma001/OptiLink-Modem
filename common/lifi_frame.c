/**
 * @file    lifi_frame.c
 * @brief   OptiLink v4 — Frame builder and parser implementation.
 *
 * Implements 3 framing modes:
 *   Mode A (LIFI_FRAME_FIXED)    — Fixed-length, backward-compatible with v3
 *   Mode B (LIFI_FRAME_VARIABLE) — HDLC-style byte-stuffed, variable-length
 *   Mode C (LIFI_FRAME_TLV)      — TLV-chained, streaming / multi-field
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#include "lifi_frame.h"
#include "lifi_crc.h"
#include <string.h>

/* ══════════════════════════════════════════════════════════════════════════
 * Helper: write a uint32 big-endian into a buffer
 * ══════════════════════════════════════════════════════════════════════════ */
static uint16_t write_u32_be(uint8_t *buf, uint16_t idx, uint32_t val)
{
    buf[idx++] = (uint8_t)(val >> 24);
    buf[idx++] = (uint8_t)(val >> 16);
    buf[idx++] = (uint8_t)(val >>  8);
    buf[idx++] = (uint8_t)(val      );
    return idx;
}

static uint32_t read_u32_be(const uint8_t *buf, uint16_t idx)
{
    return ((uint32_t)buf[idx] << 24) |
           ((uint32_t)buf[idx+1] << 16) |
           ((uint32_t)buf[idx+2] <<  8) |
            (uint32_t)buf[idx+3];
}

static uint16_t write_u16_be(uint8_t *buf, uint16_t idx, uint16_t val)
{
    buf[idx++] = (uint8_t)(val >> 8);
    buf[idx++] = (uint8_t)(val     );
    return idx;
}

static uint16_t read_u16_be(const uint8_t *buf, uint16_t idx)
{
    return (uint16_t)((buf[idx] << 8) | buf[idx+1]);
}

/* ══════════════════════════════════════════════════════════════════════════
 * MODE A — FIXED FRAME
 *
 * Layout (bytes):
 *   [Preamble: 4B][Sync: 4B][Hdr: 1B][Seq: 1B][PayLen: 1B][Payload: 0-248B][CRC16: 2B]
 *   Total overhead: 13 bytes
 *
 * Preamble pattern: 0xAAAAAAAA (alternating 1010... for clock acquisition)
 * ══════════════════════════════════════════════════════════════════════════ */

LIFI_FRAME_RESULT LiFi_Frame_BuildFixed(const uint8_t *payload, uint16_t payloadLen,
                                         uint8_t seqNum,
                                         uint8_t mod, uint8_t enc, uint8_t fec,
                                         uint32_t syncWord,
                                         uint8_t *frameOut, uint16_t maxBytes)
{
    LIFI_FRAME_RESULT res = {0, 0, 0};

    if (payloadLen > LIFI_MAX_PAYLOAD_FIXED) return res;

    uint16_t totalBytes = 4u + 4u + 1u + 1u + 1u + payloadLen + 2u;
    if (totalBytes > maxBytes) return res;

    uint16_t idx = 0;

    /* Preamble (alternating bits for clock acquisition) */
    idx = write_u32_be(frameOut, idx, 0xAAAAAAAAu);

    /* Sync word */
    idx = write_u32_be(frameOut, idx, syncWord);

    /* Header byte: [MOD:2 | ENC:2 | FEC:2 | LEN_HI:2]
     * LEN_HI = upper 2 bits of payloadLen (allows up to 1023 with 8-bit len) */
    frameOut[idx++] = LiFi_Protocol_PackHeader(mod & 0x07u, enc & 0x07u,
                                                fec & 0x03u);

    /* Sequence number */
    frameOut[idx++] = seqNum;

    /* Payload length (lower 8 bits) */
    frameOut[idx++] = (uint8_t)(payloadLen & 0xFFu);

    /* Payload */
    if (payload && payloadLen > 0) {
        memcpy(&frameOut[idx], payload, payloadLen);
        idx += payloadLen;
    }

    /* CRC-16 over [Sync + Hdr + Seq + PayLen + Payload] */
    uint16_t crc = LiFi_CRC16(&frameOut[4], idx - 4u);
    idx = write_u16_be(frameOut, idx, crc);

    res.totalBytes = idx;
    res.totalBits  = idx * 8u;
    res.success    = 1;
    return res;
}

LIFI_FRAME_PARSED LiFi_Frame_ParseFixed(const uint8_t *frameIn, uint16_t frameLen)
{
    LIFI_FRAME_PARSED p;
    memset(&p, 0, sizeof(p));

    /* Minimum frame: sync(4) + hdr(1) + seq(1) + payLen(1) + crc(2) = 9 bytes */
    if (frameIn == 0 || frameLen < 9u) return p;

    uint16_t idx = 0;

    /* Read sync word (skip if already stripped by sync detector) */
    uint32_t sync = read_u32_be(frameIn, idx); idx += 4;
    (void)sync;   /* Sync already verified by caller */

    /* Header */
    uint8_t hdr = frameIn[idx++];
    p.modulation = LiFi_Protocol_GetMod(hdr);
    p.encoding   = LiFi_Protocol_GetEnc(hdr);
    p.fec        = LiFi_Protocol_GetFec(hdr);
    /* Sequence */
    p.seqNum = frameIn[idx++];

    /* Payload length */
    uint8_t lenLo = frameIn[idx++];
    p.payloadLen = lenLo;

    /* Bounds check */
    if (idx + p.payloadLen + 2u > frameLen) return p;

    p.payload = &frameIn[idx];
    idx += p.payloadLen;

    /* CRC check */
    uint16_t rxCrc  = read_u16_be(frameIn, idx);
    uint16_t calcCrc = LiFi_CRC16(&frameIn[4], idx - 4u);
    p.crcValid = (rxCrc == calcCrc) ? 1u : 0u;

    return p;
}

/* ══════════════════════════════════════════════════════════════════════════
 * MODE B — VARIABLE FRAME (HDLC-style byte stuffing)
 *
 * Layout (bytes, before stuffing):
 *   [0x7E][Sync: 4B][Hdr16: 2B][Len16: 2B][Payload: 0-1024B][CRC32: 4B][0x7E]
 *
 * Byte stuffing: 0x7E → {0x7D, 0x5E}, 0x7D → {0x7D, 0x5D}
 * Applied to everything between the two flag bytes.
 * ══════════════════════════════════════════════════════════════════════════ */

/* Write one byte with HDLC stuffing */
static uint16_t hdlc_write_byte(uint8_t *buf, uint16_t idx, uint8_t byte, uint16_t max)
{
    if (byte == LIFI_HDLC_FLAG || byte == LIFI_HDLC_ESCAPE) {
        if (idx + 1 < max) {
            buf[idx++] = LIFI_HDLC_ESCAPE;
            buf[idx++] = byte ^ LIFI_HDLC_XOR_BYTE;
        }
    } else {
        if (idx < max) buf[idx++] = byte;
    }
    return idx;
}

LIFI_FRAME_RESULT LiFi_Frame_BuildVariable(const uint8_t *payload, uint16_t payloadLen,
                                             uint8_t mod, uint8_t enc, uint8_t fec,
                                             uint32_t syncWord,
                                             uint8_t *frameOut, uint16_t maxBytes)
{
    LIFI_FRAME_RESULT res = {0, 0, 0};
    if (payloadLen > LIFI_MAX_PAYLOAD_VARIABLE) return res;

    /* Build unstuffed inner content into scratch buffer */
    uint8_t inner[LIFI_MAX_PAYLOAD_VARIABLE + 16];
    uint16_t iIdx = 0;

    /* Sync word */
    iIdx = write_u32_be(inner, iIdx, syncWord);

    /* Header 16-bit: [MOD:3 | ENC:3 | FEC:2 | RSVD:8] */
    uint16_t hdr16 = (uint16_t)(((mod & 0x07u) << 13) |
                                 ((enc & 0x07u) << 10) |
                                 ((fec & 0x03u) <<  8));
    iIdx = write_u16_be(inner, iIdx, hdr16);

    /* Length */
    iIdx = write_u16_be(inner, iIdx, payloadLen);

    /* Payload */
    if (payload && payloadLen > 0) {
        memcpy(&inner[iIdx], payload, payloadLen);
        iIdx += payloadLen;
    }

    /* CRC-32 */
    uint32_t crc32 = LiFi_CRC32(inner, iIdx);
    iIdx = write_u32_be(inner, iIdx, crc32);

    /* Output: flag, stuffed content, flag */
    uint16_t oIdx = 0;
    if (oIdx < maxBytes) frameOut[oIdx++] = LIFI_HDLC_FLAG;
    for (uint16_t i = 0; i < iIdx && oIdx < maxBytes - 1u; i++) {
        oIdx = hdlc_write_byte(frameOut, oIdx, inner[i], maxBytes);
    }
    if (oIdx < maxBytes) frameOut[oIdx++] = LIFI_HDLC_FLAG;

    res.totalBytes = oIdx;
    res.totalBits  = oIdx * 8u;
    res.success    = 1;
    return res;
}

LIFI_FRAME_PARSED LiFi_Frame_ParseVariable(const uint8_t *frameIn, uint16_t frameLen)
{
    LIFI_FRAME_PARSED p;
    memset(&p, 0, sizeof(p));

    if (frameIn == 0 || frameLen < 15u) return p;

    /* De-stuff: collect bytes between flags into scratch */
    static uint8_t unstuffed[LIFI_MAX_PAYLOAD_VARIABLE + 16];
    uint16_t uLen = 0;
    uint8_t escape = 0;

    for (uint16_t i = 0; i < frameLen && uLen < sizeof(unstuffed); i++) {
        uint8_t b = frameIn[i];
        if (b == LIFI_HDLC_FLAG) continue;
        if (b == LIFI_HDLC_ESCAPE) { escape = 1; continue; }
        if (escape) { b ^= LIFI_HDLC_XOR_BYTE; escape = 0; }
        unstuffed[uLen++] = b;
    }

    if (uLen < 13u) return p;

    uint16_t idx = 0;

    /* Sync */
    uint32_t sync = read_u32_be(unstuffed, idx); idx += 4;
    (void)sync;

    /* Header 16-bit */
    uint16_t hdr16 = read_u16_be(unstuffed, idx); idx += 2;
    p.modulation = (hdr16 >> 13) & 0x07u;
    p.encoding   = (hdr16 >> 10) & 0x07u;
    p.fec        = (hdr16 >>  8) & 0x03u;

    /* Length */
    p.payloadLen = read_u16_be(unstuffed, idx); idx += 2;

    if (idx + p.payloadLen + 4u > uLen) return p;

    p.payload = &unstuffed[idx];
    idx += p.payloadLen;

    /* CRC-32 check */
    uint32_t rxCrc32   = read_u32_be(unstuffed, idx);
    uint32_t calcCrc32 = LiFi_CRC32(unstuffed, idx);
    p.crcValid = (rxCrc32 == calcCrc32) ? 1u : 0u;

    return p;
}

/* ══════════════════════════════════════════════════════════════════════════
 * MODE C — TLV-CHAINED FRAME
 *
 * Layout:
 *   [Preamble 4B][Sync 4B][TLV₁][TLV₂]...[END marker 0x00]
 *
 * Each TLV: [Type:4b | Len_Hi:4b][Len_Lo:8b][Value: Len bytes][CRC-8]
 * ══════════════════════════════════════════════════════════════════════════ */

LIFI_FRAME_RESULT LiFi_Frame_BuildTLV(const uint8_t *payload, uint16_t payloadLen,
                                        uint8_t tlvType,
                                        uint32_t syncWord,
                                        uint8_t *frameOut, uint16_t maxBytes)
{
    LIFI_FRAME_RESULT res = {0, 0, 0};

    /* Header overhead: preamble(4) + sync(4) + TLV_header(2) + CRC8(1) + END(1) */
    uint16_t overhead = 4u + 4u + 2u + 1u + 1u;
    if (payload == 0 || overhead + payloadLen > maxBytes) return res;

    uint16_t idx = 0;

    /* Preamble */
    idx = write_u32_be(frameOut, idx, 0xAAAAAAAAu);

    /* Sync word */
    idx = write_u32_be(frameOut, idx, syncWord);

    /* TLV header: [Type:4b | Len_Hi:4b][Len_Lo:8b] */
    uint8_t lenHi4 = (uint8_t)((payloadLen >> 8) & 0x0Fu);
    frameOut[idx++] = (uint8_t)((tlvType & 0x0Fu) << 4) | lenHi4;
    frameOut[idx++] = (uint8_t)(payloadLen & 0xFFu);

    /* Value */
    memcpy(&frameOut[idx], payload, payloadLen);
    idx += payloadLen;

    /* CRC-8 over TLV header + value */
    uint16_t tlvStart = 8u;   /* After preamble + sync */
    frameOut[idx++] = LiFi_CRC8(&frameOut[tlvStart], idx - tlvStart);

    /* End marker */
    frameOut[idx++] = LIFI_TLV_TYPE_END;

    res.totalBytes = idx;
    res.totalBits  = idx * 8u;
    res.success    = 1;
    return res;
}
