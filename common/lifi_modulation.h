/**
 * @file    lifi_modulation.h
 * @brief   OptiLink v4 — Modulation/Demodulation engine (5 schemes).
 *
 * Supported: OOK, 2-PPM, 4-PPM, VPPM, Manchester-OOK.
 *
 * The modulator converts data bits into channel symbols (time-domain samples
 * or bit-level representations). The demodulator converts received samples
 * back to data bits.
 *
 * For baseband intensity modulation on an MCU, the "modulated output" is
 * a sequence of GPIO states (high/low) or analog levels driven at the
 * bit-clock rate. The modulator produces a bit stream that the TX hardware
 * layer clocks out.
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#ifndef LIFI_MODULATION_H
#define LIFI_MODULATION_H

#include <stdint.h>
#include "lifi_protocol.h"

/**
 * @brief  Modulation context — holds state for multi-bit symbol modulations.
 */
typedef struct {
    uint8_t  scheme;         /**< LIFI_MOD_xxx enum value               */
    float    dimmingRatio;   /**< VPPM dimming ratio d ∈ [0.1, 0.9]    */
    uint16_t samplesPerBit;  /**< For PPM slot timing                  */
} LIFI_MOD_CTX;

/**
 * @brief  Initialize modulation context.
 */
void LiFi_Mod_Init(LIFI_MOD_CTX *ctx, uint8_t scheme,
                    float dimmingRatio, uint16_t samplesPerBit);

/**
 * @brief  Modulate data bits into channel symbols.
 *
 * @param  ctx       Modulation context.
 * @param  bitsIn    Input data bits (after line encoding).
 * @param  numBits   Number of input bits.
 * @param  symbolsOut Output channel symbol buffer (GPIO states).
 * @param  maxSymbols Size of symbolsOut buffer.
 * @return Number of channel symbols written.
 *
 * Expansion:
 *   OOK:             1:1 (1 symbol per bit)
 *   2-PPM:           1:2 (2 slots per bit)
 *   4-PPM:           2:4 (4 slots per 2 bits)
 *   VPPM:            1:2 (2 half-periods per bit, position varies by d)
 *   Manchester-OOK:  1:2 (2 half-bits per bit)
 */
uint16_t LiFi_Mod_Modulate(LIFI_MOD_CTX *ctx,
                            const uint8_t *bitsIn, uint16_t numBits,
                            uint8_t *symbolsOut, uint16_t maxSymbols);

/**
 * @brief  Demodulate channel symbols back to data bits.
 *
 * @param  ctx        Modulation context.
 * @param  symbolsIn  Input channel symbols (after timing recovery).
 * @param  numSymbols Number of input symbols.
 * @param  bitsOut    Output data bits.
 * @param  maxBits    Size of bitsOut buffer.
 * @return Number of data bits recovered.
 */
uint16_t LiFi_Mod_Demodulate(LIFI_MOD_CTX *ctx,
                              const uint8_t *symbolsIn, uint16_t numSymbols,
                              uint8_t *bitsOut, uint16_t maxBits);

/**
 * @brief  Get the channel symbol count for a given number of data bits.
 */
uint16_t LiFi_Mod_GetSymbolCount(uint8_t scheme, uint16_t dataBits);

/**
 * @brief  Get bits per symbol for the scheme (for throughput calculations).
 */
float LiFi_Mod_GetBitsPerSymbol(uint8_t scheme);

#endif /* LIFI_MODULATION_H */
