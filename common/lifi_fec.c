/**
 * @file    lifi_fec.c
 * @brief   OptiLink v4 — FEC encode/decode implementation.
 *
 * Implements:
 *   Tier 1: Hamming(7,4) — XOR-based, O(n)
 *   Tier 2: RS(15,11) over GF(2⁴) — GF arithmetic + Berlekamp-Massey
 *   Tier 3: Conv(2,1,3) + Viterbi — 4-state trellis, hard decision
 *
 * All algorithms are chosen for MCU-grade complexity (STM32F412: 100MHz M4F).
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#include "lifi_fec.h"
#include <string.h>

/* ═══════════════════════════════════════════════════════════════════════════
 *  TIER 1: HAMMING(7,4)
 *
 *  Systematic encoding:  [d0 d1 d2 d3 | p0 p1 p2]
 *    p0 = d0 ⊕ d2 ⊕ d3
 *    p1 = d0 ⊕ d1 ⊕ d3
 *    p2 = d1 ⊕ d2 ⊕ d3
 *
 *  Syndrome decoding:
 *    s0 = r0 ⊕ r2 ⊕ r3 ⊕ r4
 *    s1 = r0 ⊕ r1 ⊕ r3 ⊕ r5
 *    s2 = r1 ⊕ r2 ⊕ r3 ⊕ r6
 *    syndrome = s2<<2 | s1<<1 | s0  →  error position (1-indexed)
 * ═══════════════════════════════════════════════════════════════════════════ */

uint16_t LiFi_FEC_Hamming_Encode(const uint8_t *dataIn, uint16_t numBits,
                                  uint8_t *codeOut, uint16_t maxBits)
{
    uint16_t outIdx = 0;
    uint16_t inIdx  = 0;

    while (inIdx + 3 < numBits && outIdx + 6 < maxBits) {
        uint8_t d0 = dataIn[inIdx]     & 1u;
        uint8_t d1 = dataIn[inIdx + 1] & 1u;
        uint8_t d2 = dataIn[inIdx + 2] & 1u;
        uint8_t d3 = dataIn[inIdx + 3] & 1u;

        /* Data bits (systematic) */
        codeOut[outIdx]     = d0;
        codeOut[outIdx + 1] = d1;
        codeOut[outIdx + 2] = d2;
        codeOut[outIdx + 3] = d3;

        /* Parity bits */
        codeOut[outIdx + 4] = d0 ^ d2 ^ d3;   /* p0 */
        codeOut[outIdx + 5] = d0 ^ d1 ^ d3;   /* p1 */
        codeOut[outIdx + 6] = d1 ^ d2 ^ d3;   /* p2 */

        inIdx  += 4;
        outIdx += 7;
    }
    return outIdx;
}

uint16_t LiFi_FEC_Hamming_Decode(const uint8_t *codeIn, uint16_t numBits,
                                  uint8_t *dataOut, uint16_t maxBits,
                                  uint16_t *corrections)
{
    uint16_t outIdx = 0;
    uint16_t inIdx  = 0;
    uint16_t corr   = 0;

    while (inIdx + 6 < numBits && outIdx + 3 < maxBits) {
        /* Copy received block into mutable array */
        uint8_t r[7];
        for (int i = 0; i < 7; i++) r[i] = codeIn[inIdx + i] & 1u;

        /* Compute syndrome */
        uint8_t s0 = r[0] ^ r[2] ^ r[3] ^ r[4];
        uint8_t s1 = r[0] ^ r[1] ^ r[3] ^ r[5];
        uint8_t s2 = r[1] ^ r[2] ^ r[3] ^ r[6];
        uint8_t syndrome = (s2 << 2) | (s1 << 1) | s0;

        /* Correct single-bit error */
        if (syndrome != 0 && syndrome <= 7) {
            /* Syndrome gives 1-indexed position in [r0..r6] */
            /* Position mapping: syndrome 1→r4, 2→r5, 3→r0, 4→r6, 5→r1, 6→r2, 7→r3 */
            static const uint8_t syndrome_to_pos[8] = {0xFF, 4, 5, 0, 6, 1, 2, 3};
            uint8_t errPos = syndrome_to_pos[syndrome];
            if (errPos < 7) {
                r[errPos] ^= 1u;
                corr++;
            }
        }

        /* Extract data bits */
        dataOut[outIdx]     = r[0];
        dataOut[outIdx + 1] = r[1];
        dataOut[outIdx + 2] = r[2];
        dataOut[outIdx + 3] = r[3];

        inIdx  += 7;
        outIdx += 4;
    }

    if (corrections) *corrections = corr;
    return outIdx;
}

/* ═══════════════════════════════════════════════════════════════════════════
 *  TIER 2: REED-SOLOMON RS(15,11) over GF(2⁴)
 *
 *  Primitive polynomial: p(x) = x⁴ + x + 1  →  0x13
 *  α = 0x02 is a primitive element
 *
 *  Generator polynomial:
 *    g(x) = (x-α)(x-α²)(x-α³)(x-α⁴)
 *
 *  Encoding: systematic — append 4 parity symbols to 11 data symbols.
 *  Decoding: syndrome → Berlekamp-Massey → Chien search → Forney.
 * ═══════════════════════════════════════════════════════════════════════════ */

#define GF_SIZE     16   /* 2^4 */
#define GF_PRIM     0x13 /* x^4 + x + 1 */
#define RS_N        15
#define RS_K        11
#define RS_2T       4    /* n - k = 2t */
#define RS_T        2

/* GF(2⁴) exponent and log tables */
static uint8_t gf_exp[32];   /* α^i for i=0..14, with wrap */
static uint8_t gf_log[16];   /* log_α(x) for x=1..15 */
static uint8_t gf_tables_initialized = 0;

static void gf_init(void)
{
    if (gf_tables_initialized) return;

    memset(gf_exp, 0, sizeof(gf_exp));
    memset(gf_log, 0, sizeof(gf_log));

    uint8_t x = 1;
    for (int i = 0; i < 15; i++) {
        gf_exp[i] = x;
        gf_log[x] = (uint8_t)i;
        x <<= 1;
        if (x & 0x10) x ^= (GF_PRIM & 0x0F); /* Reduce mod primitive poly */
    }
    /* Extend for easier modular reduction */
    for (int i = 15; i < 30; i++) {
        gf_exp[i] = gf_exp[i - 15];
    }
    gf_tables_initialized = 1;
}

static uint8_t gf_mul(uint8_t a, uint8_t b)
{
    if (a == 0 || b == 0) return 0;
    return gf_exp[(gf_log[a] + gf_log[b]) % 15];
}

static uint8_t gf_inv(uint8_t a)
{
    if (a == 0) return 0;
    return gf_exp[15 - gf_log[a]];
}

static uint8_t gf_pow(uint8_t a, uint8_t n)
{
    if (a == 0) return 0;
    return gf_exp[(gf_log[a] * n) % 15];
}

uint16_t LiFi_FEC_RS_Encode(const uint8_t *dataIn, uint16_t numSymbols,
                             uint8_t *codeOut, uint16_t maxSymbols)
{
    gf_init();

    uint16_t outIdx = 0;
    uint16_t inIdx  = 0;

    /* Generator polynomial coefficients g(x) = (x-α)(x-α²)(x-α³)(x-α⁴) */
    /* Computed offline: g = [g0, g1, g2, g3, g4] where g4 = 1 (monic) */
    uint8_t g[RS_2T + 1];
    memset(g, 0, sizeof(g));
    g[0] = 1;

    for (int i = 1; i <= RS_2T; i++) {
        /* Multiply g by (x - α^i) */
        for (int j = i; j >= 1; j--) {
            g[j] = g[j - 1] ^ gf_mul(g[j], gf_exp[i]);
        }
        g[0] = gf_mul(g[0], gf_exp[i]);
    }

    while (inIdx < numSymbols && outIdx + RS_N - 1 < maxSymbols) {
        /* Copy data symbols (pad with 0 if partial block) */
        uint8_t msg[RS_N];
        memset(msg, 0, sizeof(msg));
        for (int i = 0; i < RS_K; i++) {
            if (inIdx + i < numSymbols) {
                msg[i] = dataIn[inIdx + i] & 0x0Fu;
            } else {
                msg[i] = 0;
            }
        }

        /* Compute parity via polynomial division: msg(x)·x^(n-k) mod g(x) */
        uint8_t rem[RS_2T];
        memset(rem, 0, sizeof(rem));

        for (int i = 0; i < RS_K; i++) {
            uint8_t feedback = msg[i] ^ rem[RS_2T - 1];
            for (int j = RS_2T - 1; j > 0; j--) {
                rem[j] = rem[j - 1] ^ gf_mul(feedback, g[j]);
            }
            rem[0] = gf_mul(feedback, g[0]);
        }

        /* Output: [data | parity] */
        for (int i = 0; i < RS_K; i++) {
            codeOut[outIdx++] = msg[i];
        }
        for (int i = RS_2T - 1; i >= 0; i--) {
            codeOut[outIdx++] = rem[i];
        }
        inIdx += RS_K;
    }
    return outIdx;
}

uint16_t LiFi_FEC_RS_Decode(const uint8_t *codeIn, uint16_t numSymbols,
                             uint8_t *dataOut, uint16_t maxSymbols,
                             uint16_t *corrections)
{
    gf_init();

    uint16_t outIdx = 0;
    uint16_t inIdx  = 0;
    uint16_t corr   = 0;

    while (inIdx + RS_N - 1 < numSymbols && outIdx < maxSymbols) {
        uint8_t r[RS_N];
        for (int i = 0; i < RS_N; i++) r[i] = codeIn[inIdx + i] & 0x0Fu;

        /* Step 1: Compute syndromes S1..S4 */
        uint8_t S[RS_2T + 1]; /* S[1]..S[4] */
        memset(S, 0, sizeof(S));
        uint8_t hasError = 0;

        for (int i = 1; i <= RS_2T; i++) {
            S[i] = 0;
            for (int j = 0; j < RS_N; j++) {
                S[i] ^= gf_mul(r[j], gf_pow(gf_exp[i], (uint8_t)(RS_N - 1 - j)));
            }
            if (S[i] != 0) hasError = 1;
        }

        if (!hasError) {
            /* No errors — copy data symbols (truncate if partial) */
            for (int i = 0; i < RS_K && outIdx < maxSymbols; i++) {
                dataOut[outIdx++] = r[i];
            }
            inIdx += RS_N;
            continue;
        }

        /* Step 2: Berlekamp-Massey algorithm */
        uint8_t L[RS_2T + 2]; /* Error locator polynomial */
        uint8_t C[RS_2T + 2]; /* Connection polynomial */
        memset(L, 0, sizeof(L));
        memset(C, 0, sizeof(C));
        L[0] = 1; C[0] = 1;
        int lenL = 0;

        for (int n = 1; n <= RS_2T; n++) {
            /* Compute discrepancy */
            uint8_t d = S[n];
            for (int i = 1; i <= lenL; i++) {
                d ^= gf_mul(L[i], S[n - i]);
            }

            if (d == 0) {
                /* Shift C */
                for (int i = RS_2T; i > 0; i--) C[i] = C[i - 1];
                C[0] = 0;
            } else {
                uint8_t T[RS_2T + 2];
                memcpy(T, L, sizeof(T));

                for (int i = 0; i <= RS_2T; i++) {
                    L[i] ^= gf_mul(d, C[i]);
                }

                if (2 * lenL < n) {
                    lenL = n - lenL;
                    uint8_t dInv = gf_inv(d);
                    for (int i = 0; i <= RS_2T; i++) {
                        C[i] = gf_mul(T[i], dInv);
                    }
                }
                /* Shift C */
                for (int i = RS_2T; i > 0; i--) C[i] = C[i - 1];
                C[0] = 0;
            }
        }

        /* Step 3: Chien search — find error locations */
        uint8_t errLoc[RS_T];
        int numErrors = 0;
        for (int i = 0; i < RS_N && numErrors < RS_T; i++) {
            uint8_t eval = 0;
            for (int j = 0; j <= lenL; j++) {
                eval ^= gf_mul(L[j], gf_pow(gf_exp[i], (uint8_t)j));
            }
            if (eval == 0) {
                errLoc[numErrors++] = (uint8_t)(RS_N - 1 - i);
            }
        }

        if (numErrors != lenL) {
            /* Uncorrectable error — output raw data (truncate if partial) */
            for (int i = 0; i < RS_K && outIdx < maxSymbols; i++) {
                dataOut[outIdx++] = r[i];
            }
        } else {
            /* Step 4: Forney's algorithm — compute error magnitudes */
            for (int e = 0; e < numErrors; e++) {
                uint8_t Xi = gf_exp[RS_N - 1 - errLoc[e]]; /* Error locator value */
                uint8_t Xi_inv = gf_inv(Xi);

                /* Evaluate syndrome polynomial at Xi_inv */
                uint8_t omega = 0;
                for (int i = 1; i <= RS_2T; i++) {
                    omega ^= gf_mul(S[i], gf_pow(Xi_inv, (uint8_t)(i - 1)));
                }

                /* Evaluate formal derivative of L at Xi_inv */
                uint8_t Lprime = 0;
                for (int i = 1; i <= lenL; i += 2) {
                    Lprime ^= gf_mul(L[i], gf_pow(Xi_inv, (uint8_t)(i - 1)));
                }

                if (Lprime != 0) {
                    uint8_t magnitude = gf_mul(omega, gf_inv(Lprime));
                    r[errLoc[e]] ^= magnitude;
                }
            }
            corr += (uint16_t)numErrors;

            for (int i = 0; i < RS_K && outIdx < maxSymbols; i++) {
                dataOut[outIdx++] = r[i];
            }
        }
        inIdx += RS_N;
    }

    if (corrections) *corrections = corr;
    return outIdx;
}

/* ═══════════════════════════════════════════════════════════════════════════
 *  TIER 3: CONVOLUTIONAL CODE (2,1,3) + VITERBI DECODER
 *
 *  Rate: R = 1/2, Constraint length: K = 3
 *  Generators: g1 = 7₈ = 0b111, g2 = 5₈ = 0b101
 *  States: 4 (2^(K-1))
 *  Free distance: d_free = 5
 *
 *  Output per input bit:
 *    c1 = u_k ⊕ u_{k-1} ⊕ u_{k-2}   (g1)
 *    c2 = u_k ⊕ u_{k-2}              (g2)
 *
 *  Viterbi: hard-decision, traceback depth = 15.
 * ═══════════════════════════════════════════════════════════════════════════ */

#define CONV_K          3
#define CONV_STATES     4       /* 2^(K-1) */
#define CONV_G1         0x07    /* 111 binary */
#define CONV_G2         0x05    /* 101 binary */
#define VITERBI_TB      15      /* Traceback depth */

/* Popcount for a small integer (for branch metric) */
static uint8_t popcount8(uint8_t x)
{
    uint8_t c = 0;
    while (x) { c += (x & 1); x >>= 1; }
    return c;
}

uint16_t LiFi_FEC_Conv_Encode(const uint8_t *dataIn, uint16_t numBits,
                               uint8_t *codeOut, uint16_t maxBits)
{
    uint16_t outIdx = 0;
    uint8_t state = 0;   /* Shift register state (K-1 = 2 bits) */

    for (uint16_t i = 0; i < numBits; i++) {
        uint8_t input = dataIn[i] & 1u;

        /* New state = [input, state[1]] */
        uint8_t regIn = (input << (CONV_K - 1)) | state;

        /* Output c1 = XOR of bits selected by g1 */
        uint8_t c1 = popcount8(regIn & CONV_G1) & 1u;
        /* Output c2 = XOR of bits selected by g2 */
        uint8_t c2 = popcount8(regIn & CONV_G2) & 1u;

        if (outIdx + 1 < maxBits) {
            codeOut[outIdx++] = c1;
            codeOut[outIdx++] = c2;
        }

        /* Shift state */
        state = ((input << 1) | (state >> 1)) & (CONV_STATES - 1);
    }

    /* Flush tail: K-1 = 2 zero bits to drive encoder back to state 0 */
    for (int i = 0; i < CONV_K - 1; i++) {
        uint8_t regIn = state;  /* input = 0 */
        uint8_t c1 = popcount8(regIn & CONV_G1) & 1u;
        uint8_t c2 = popcount8(regIn & CONV_G2) & 1u;

        if (outIdx + 1 < maxBits) {
            codeOut[outIdx++] = c1;
            codeOut[outIdx++] = c2;
        }
        state = (state >> 1) & (CONV_STATES - 1);
    }

    return outIdx;
}

uint16_t LiFi_FEC_Viterbi_Decode(const uint8_t *codeIn, uint16_t numBits,
                                  uint8_t *dataOut, uint16_t maxBits)
{
    uint16_t numPairs = numBits / 2;
    if (numPairs == 0) return 0;

    /* Allocate trellis on stack (feasible: 4 states × ~512 steps max) */
    #define MAX_TRELLIS 512
    uint16_t steps = (numPairs < MAX_TRELLIS) ? numPairs : MAX_TRELLIS;

    uint16_t pathMetric[CONV_STATES];
    uint16_t newMetric[CONV_STATES];
    uint8_t  survivor[MAX_TRELLIS][CONV_STATES]; /* Previous state */

    /* Initialize: state 0 has metric 0, others have ∞ */
    pathMetric[0] = 0;
    for (int s = 1; s < CONV_STATES; s++) pathMetric[s] = 0xFFFFu;

    /* Pre-compute expected outputs for each (state, input) pair */
    uint8_t expOut[CONV_STATES][2]; /* [state][input] → 2-bit output */
    for (uint8_t s = 0; s < CONV_STATES; s++) {
        for (uint8_t inp = 0; inp <= 1; inp++) {
            uint8_t regIn = (inp << (CONV_K - 1)) | s;
            uint8_t c1 = popcount8(regIn & CONV_G1) & 1u;
            uint8_t c2 = popcount8(regIn & CONV_G2) & 1u;
            expOut[s][inp] = (c1 << 1) | c2;
        }
    }

    /* Forward pass: compute path metrics */
    for (uint16_t t = 0; t < steps; t++) {
        uint8_t rxPair = ((codeIn[t * 2] & 1u) << 1) | (codeIn[t * 2 + 1] & 1u);

        for (int ns = 0; ns < CONV_STATES; ns++) newMetric[ns] = 0xFFFFu;

        for (uint8_t s = 0; s < CONV_STATES; s++) {
            if (pathMetric[s] >= 0xFFF0u) continue;

            for (uint8_t inp = 0; inp <= 1; inp++) {
                /* Next state */
                uint8_t nextState = ((inp << 1) | (s >> 1)) & (CONV_STATES - 1);

                /* Branch metric = Hamming distance */
                uint8_t branchMetric = popcount8(rxPair ^ expOut[s][inp]);
                uint16_t candidate = pathMetric[s] + branchMetric;

                if (candidate < newMetric[nextState]) {
                    newMetric[nextState] = candidate;
                    survivor[t][nextState] = s;
                }
            }
        }

        for (int s = 0; s < CONV_STATES; s++) pathMetric[s] = newMetric[s];
    }

    /* Find best final state */
    uint8_t bestState = 0;
    uint16_t bestMetric = pathMetric[0];
    for (uint8_t s = 1; s < CONV_STATES; s++) {
        if (pathMetric[s] < bestMetric) {
            bestMetric = pathMetric[s];
            bestState = s;
        }
    }

    /* Traceback */
    uint8_t traceback[MAX_TRELLIS];
    uint16_t tbLen = 0;
    uint8_t curState = bestState;

    for (int t = (int)steps - 1; t >= 0; t--) {
        uint8_t prevState = survivor[t][curState];
        /* The input bit that caused transition prevState → curState */
        /* nextState = (input<<1 | prevState>>1), so input = curState >> 1 ... */
        /* Actually: nextState = (input << 1 | s >> 1) & 3 */
        /* curState = nextState, prevState = s */
        /* input << 1 = (curState & 2), so input = (curState >> 1) & 1 */
        uint8_t inputBit = (curState >> 1) & 1u;
        traceback[tbLen++] = inputBit;
        curState = prevState;
    }

    /* Reverse traceback into output (exclude K-1 tail bits) */
    uint16_t dataLen = 0;
    uint16_t tailBits = CONV_K - 1;
    uint16_t usable = (tbLen > tailBits) ? (tbLen - tailBits) : 0;
    if (usable > maxBits) usable = maxBits;

    for (int i = (int)tbLen - 1; i >= (int)tailBits && dataLen < usable; i--) {
        dataOut[dataLen++] = traceback[i];
    }

    return dataLen;
    #undef MAX_TRELLIS
}

/* ═══════════════════════════════════════════════════════════════════════════
 *  UNIFIED FEC DISPATCHERS
 * ═══════════════════════════════════════════════════════════════════════════ */

uint16_t LiFi_FEC_Encode(uint8_t fecType, const uint8_t *dataIn, uint16_t numUnits,
                          uint8_t *codeOut, uint16_t maxOut)
{
    switch (fecType) {
        case LIFI_FEC_HAMMING74:
            return LiFi_FEC_Hamming_Encode(dataIn, numUnits, codeOut, maxOut);
        case LIFI_FEC_RS1511:
            return LiFi_FEC_RS_Encode(dataIn, numUnits, codeOut, maxOut);
        case LIFI_FEC_CONV_VITERBI:
            return LiFi_FEC_Conv_Encode(dataIn, numUnits, codeOut, maxOut);
        case LIFI_FEC_NONE:
        default: {
            uint16_t n = (numUnits < maxOut) ? numUnits : maxOut;
            memcpy(codeOut, dataIn, n);
            return n;
        }
    }
}

uint16_t LiFi_FEC_Decode(uint8_t fecType, const uint8_t *codeIn, uint16_t numUnits,
                          uint8_t *dataOut, uint16_t maxOut, uint16_t *corrections)
{
    if (corrections) *corrections = 0;

    switch (fecType) {
        case LIFI_FEC_HAMMING74:
            return LiFi_FEC_Hamming_Decode(codeIn, numUnits, dataOut, maxOut, corrections);
        case LIFI_FEC_RS1511:
            return LiFi_FEC_RS_Decode(codeIn, numUnits, dataOut, maxOut, corrections);
        case LIFI_FEC_CONV_VITERBI:
            return LiFi_FEC_Viterbi_Decode(codeIn, numUnits, dataOut, maxOut);
        case LIFI_FEC_NONE:
        default: {
            uint16_t n = (numUnits < maxOut) ? numUnits : maxOut;
            memcpy(dataOut, codeIn, n);
            return n;
        }
    }
}

uint16_t LiFi_FEC_GetCodedSize(uint8_t fecType, uint16_t inputUnits)
{
    switch (fecType) {
        case LIFI_FEC_HAMMING74:
            return (inputUnits / 4) * 7 + ((inputUnits % 4) ? 7 : 0);
        case LIFI_FEC_RS1511:
            return (inputUnits / RS_K) * RS_N + ((inputUnits % RS_K) ? RS_N : 0);
        case LIFI_FEC_CONV_VITERBI:
            return (inputUnits + CONV_K - 1) * 2; /* Rate 1/2 + tail */
        case LIFI_FEC_NONE:
        default:
            return inputUnits;
    }
}
