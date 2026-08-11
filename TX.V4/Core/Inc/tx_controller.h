/**
 * @file    tx_controller.h
 * @brief   OptiLink v4 TX — Pipeline orchestrator.
 *
 * Drives the full TX chain:
 *   Fragment → FEC Encode → Interleave → Line Encode → Modulate → Frame → HW
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#ifndef TX_CONTROLLER_H
#define TX_CONTROLLER_H

#include <stdint.h>
#include "lifi_config.h"

typedef enum {
    TX_STATE_IDLE         = 0,
    TX_STATE_PREAMBLE     = 1,
    TX_STATE_SENDING_BITS = 2,
    TX_STATE_GAP          = 3,
    TX_STATE_DONE         = 4,
    TX_STATE_ERROR        = 5,
} TX_STATE;

typedef struct {
    TX_STATE state;
    uint16_t bitIdx;            /**< Current position in symbolBuf    */
    uint16_t totalBits;         /**< Total bits to send this frame    */
    uint32_t gapCounter;        /**< Counts down inter-packet gap     */
    uint32_t preambleCounter;   /**< Counts down preamble bits        */
    uint32_t packetsSent;
    uint32_t bytesTransmitted;
} TX_CTRL_STATE;

/**
 * @brief  Initialize TX controller and configure the full pipeline.
 * @param  cfg  Pointer to validated configuration.
 */
void TX_Controller_Init(const LIFI_CONFIG_V4 *cfg);

/**
 * @brief  Queue a message string for transmission.
 *
 * Fragments the message, runs FEC + interleave + encode + modulate,
 * builds frames, and loads them into the symbol buffer.
 *
 * @param  msg  Null-terminated ASCII string (or raw bytes + len).
 * @param  len  Length of msg in bytes.
 * @return 1 if successfully queued, 0 if busy or error.
 */
uint8_t TX_Controller_Send(const uint8_t *msg, uint16_t len);

/**
 * @brief  Main-loop tick — call this when TX_HW_BitClockFired() returns 1.
 *
 * Outputs the next symbol via TX_HW_SetSymbol().
 * Non-blocking: completes in O(1) time.
 */
void TX_Controller_Tick(void);

/**
 * @brief  Returns 1 if the controller is currently transmitting.
 */
uint8_t TX_Controller_IsBusy(void);

/**
 * @brief  Get current TX state (for debug/telemetry).
 */
const TX_CTRL_STATE *TX_Controller_GetState(void);

/**
 * @brief  Update TX mode at runtime (called by AMC on TX side).
 *
 * Takes effect on the NEXT frame. The new mod/enc/fec are stamped
 * into the frame header so RX self-reconfigures automatically.
 *
 * @param  mod  New modulation (LIFI_MODULATION enum).
 * @param  enc  New encoding   (LIFI_ENCODING enum).
 * @param  fec  New FEC        (LIFI_FEC_TYPE enum).
 */
void TX_Controller_SetMode(uint8_t mod, uint8_t enc, uint8_t fec);

#endif /* TX_CONTROLLER_H */
