#include "lifi_hal.h"
#include "lifi_config.h"
#include "tx_controller.h"
#include "tx_hw.h"
#include "rx_hw.h"
#include "rx_dsp.h"
#include "rx_dpll.h"
#include "rx_mac.h"
#include "rx_amc.h"
#include "rx_diag.h"

#include <stdio.h>
#include <string.h>

static LIFI_CONFIG_V4 s_cfg;
static RX_DSP_CTX     s_dsp;
static RX_DPLL_CTX    s_dpll;
static RX_MAC_CTX     s_mac;
static RX_AMC_CTX     s_amc;
static RX_DIAG_CTX    s_diag;
static uint16_t       s_adcSamples[LIFI_HAL_RX_BLOCK_SIZE];
static float          s_dspOut[LIFI_HAL_RX_BLOCK_SIZE];

int run_simulation(uint8_t enc, uint8_t fec)
{
    printf("\n=================================================================\n");
    printf("Testing: ENC=%u, FEC=%u\n", enc, fec);

    
    /* ── Config ── */
    LiFi_Config_V4_Init(&s_cfg);
    s_cfg.encoding = enc;
    s_cfg.fec = fec;
    LiFi_Config_V4_Validate(&s_cfg);

    /* ── TX Init ── */
    TX_Controller_Init(&s_cfg);

    /* ── RX Init ── */
    RX_DSP_Init(&s_dsp, s_cfg.agcStepSize, s_cfg.agcReference, s_cfg.noiseEstAlpha, s_cfg.envelopeRise, s_cfg.envelopeFall);
    RX_DPLL_Init(&s_dpll, s_cfg.dpllKp, s_cfg.dpllKi, s_cfg.samplesPerBit, (float)(s_cfg.samplesPerBit / 2), s_cfg.dpllLockThreshold, s_cfg.dpllUnlockThreshold);
    RX_MAC_Init(&s_mac, &s_cfg);
    RX_AMC_Init(&s_amc, &s_cfg);
    RX_Diag_Init(&s_diag, DIAG_FORMAT_TEXT, 1000u);
    RX_HW_Init(s_cfg.adcRate);
    RX_HW_Start();

    /* ── Send a test message ── */
    const char *testMsg = "OptiLink";
    TX_Controller_Send((uint8_t*)testMsg, strlen(testMsg));

    /* ── Run a completely deterministic simulated time loop ── */
    uint32_t totalSamples = s_cfg.adcRate * 5; // 5 seconds is plenty for a short message
    uint32_t sampleCount = 0;
    uint32_t txAccumulator = 0;
    
    while (sampleCount < totalSamples) {
        /* 1. TX Tick */
        txAccumulator++;
        if (txAccumulator >= s_cfg.samplesPerBit) {
            txAccumulator = 0;
            TX_Controller_Tick();
        }

        /* 2. RX Tick */
        extern uint8_t s_opticalState; 
        uint16_t base = s_opticalState ? 3000u : 100u;
        static uint32_t seed = 12345;
        seed = (1103515245 * seed + 12345);
        int16_t noise = (int16_t)((seed >> 16) % 100) - 50; 
        int32_t val = (int32_t)base + noise;
        if (val < 0) val = 0;
        if (val > 4095) val = 4095;
        
        float dspOut = 0;
        uint16_t adcVal = (uint16_t)val;
        RX_DSP_Process(&s_dsp, &adcVal, 1, &dspOut);
        
        uint8_t bitOut = 0, bitReady = 0;
        RX_DPLL_Feed(&s_dpll, dspOut, &bitOut, &bitReady);
        if (bitReady) {
            RX_MAC_FeedBit(&s_mac, bitOut);
        }

        /* 3. Check for received message */
        if (RX_MAC_MessageReady(&s_mac)) {
            static uint8_t msgBuf[RX_MAC_MSG_BUF_SIZE + 1];
            uint16_t msgLen = RX_MAC_ReadMessage(&s_mac, msgBuf, RX_MAC_MSG_BUF_SIZE);
            if (msgLen > 0) {
                msgBuf[msgLen] = '\0';
                printf("[PASS] Message Received: '%s'\n", msgBuf);
                if (strncmp((char*)msgBuf, testMsg, strlen(testMsg)) == 0) {
                    return 0; // Success!
                } else {
                    printf("[FAIL] Message mismatch!\n");
                    return 1;
                }
            }
        }
        sampleCount++;
    }

    printf("[FAIL] Timeout!\n");
    return 1;
}

int main(void)
{
    printf("Starting OptiLink x86 Unified Pipeline Simulation Suite...\n");
    LIFI_HAL_Init();
    LIFI_HAL_UART_Init(115200);

    uint8_t encodings[] = {LIFI_ENC_NRZ, LIFI_ENC_NRZ_I, LIFI_ENC_MANCHESTER, LIFI_ENC_4B5B, LIFI_ENC_8B10B};
    uint8_t fecs[] = {LIFI_FEC_NONE, LIFI_FEC_HAMMING74, LIFI_FEC_RS1511, LIFI_FEC_CONV_VITERBI};
    
    int passed = 0;
    int failed = 0;

    for (int e = 0; e < 5; e++) {
        for (int f = 0; f < 4; f++) {
            if (run_simulation(encodings[e], fecs[f]) == 0) {
                passed++;
            } else {
                failed++;
            }
        }
    }

    printf("\n=================================================================\n");
    printf("SIMULATION COMPLETE: %d PASS, %d FAIL\n", passed, failed);
    return failed == 0 ? 0 : 1;
}
