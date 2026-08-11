/**
 * @file    lifi_crc.h
 * @brief   OptiLink v4 — CRC-8, CRC-16/CCITT, and CRC-32 computation.
 *
 * All CRC functions use table-driven implementation for speed.
 * Tables are ROM-resident (const) to minimize RAM usage on STM32F412.
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#ifndef LIFI_CRC_H
#define LIFI_CRC_H

#include <stdint.h>

/**
 * @brief  Compute CRC-8/CCITT over a byte buffer.
 * @param  data   Pointer to input data.
 * @param  length Number of bytes.
 * @return 8-bit CRC value.
 *
 * Polynomial: x^8 + x^2 + x + 1  (0x07)
 * Init: 0x00, No reflect, No XOR-out.
 */
uint8_t LiFi_CRC8(const uint8_t *data, uint16_t length);

/**
 * @brief  Compute CRC-16/CCITT over a byte buffer.
 * @param  data   Pointer to input data.
 * @param  length Number of bytes.
 * @return 16-bit CRC value.
 *
 * Polynomial: x^16 + x^12 + x^5 + 1  (0x1021)
 * Init: 0xFFFF, No reflect, No XOR-out.
 */
uint16_t LiFi_CRC16(const uint8_t *data, uint16_t length);

/**
 * @brief  Compute CRC-32 over a byte buffer.
 * @param  data   Pointer to input data.
 * @param  length Number of bytes.
 * @return 32-bit CRC value.
 *
 * Polynomial: 0x04C11DB7 (reflected: 0xEDB88320)
 * Init: 0xFFFFFFFF, Reflect in/out, XOR-out: 0xFFFFFFFF.
 */
uint32_t LiFi_CRC32(const uint8_t *data, uint16_t length);

#endif /* LIFI_CRC_H */
