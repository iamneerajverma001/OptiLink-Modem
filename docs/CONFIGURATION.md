# Configuration Reference

All runtime parameters are set through the `LIFI_CONFIG_V4` struct, initialized via `LiFi_Config_V4_Init()`.

## Initialization

```c
LIFI_CONFIG_V4 cfg;
LiFi_Config_V4_Init(&cfg);   // Fills in sane defaults
// Override any field you need:
cfg.bitrate = 10000;
cfg.fecMode = LIFI_FEC_RS1511;
```

---

## TX Parameters

| Field | Type | Default | Description |
|---|---|---|---|
| `bitrate` | `uint32_t` | `400` | Symbol rate in Hz. Higher = faster but less range. |
| `modulation` | `LIFI_MODULATION` | `LIFI_MOD_OOK` | Baseband modulation scheme (OOK, PPM, VPPM). |
| `encoding` | `LIFI_ENCODING` | `LIFI_ENC_NRZ` | Line coding (NRZ, Manchester, 4B5B, 8B10B). |
| `fecMode` | `LIFI_FEC_MODE` | `LIFI_FEC_NONE` | Forward Error Correction level. |
| `maxPayloadLen` | `uint16_t` | `128` | Max fragment size in bytes per frame. |
| `interPacketGapMs` | `uint16_t` | `50` | Quiet time between frames (lets RX AGC settle). |

---

## RX Parameters

| Field | Type | Default | Description |
|---|---|---|---|
| `samplesPerBit` | `uint8_t` | `32` | ADC oversampling factor. Higher = better timing resolution. |
| `dpllKp` | `float` | `0.005` | DPLL proportional gain. Increase if lock is too slow. |
| `dpllKi` | `float` | `0.0001` | DPLL integral gain. Increase if there is permanent phase drift. |
| `syncThreshold` | `uint8_t` | `28` | Min Hamming-distance match for sync word detection (out of 32). |
| `agcTarget` | `uint16_t` | `2048` | Target amplitude for the AGC normalizer. |

---

## AMC Header Byte

The AMC mode is encoded into a single byte in the frame header:

```
Bit:  7  6  5  4  3  2  1  0
     [  MOD  ] [ ENC  ] [FEC]
      3 bits    3 bits  2 bits
```

| Field | Bits | Range | Maps to |
|---|---|---|---|
| `MOD` | `[7:5]` | 0–4 | `LIFI_MODULATION` enum |
| `ENC` | `[4:2]` | 0–5 | `LIFI_ENCODING` enum |
| `FEC` | `[1:0]` | 0–3 | `LIFI_FEC_MODE` enum |

---

## FEC Mode Details

| Enum | Name | Block Size | Parity | Correction Capability |
|---|---|---|---|---|
| `LIFI_FEC_NONE` | None | — | 0 | None |
| `LIFI_FEC_HAMMING74` | Hamming(7,4) | 7 bits | 3 bits | 1-bit errors |
| `LIFI_FEC_RS1511` | RS(15,11) | 15 symbols | 4 symbols | 2-symbol burst errors |
| `LIFI_FEC_RS25523` | RS(255,239) | 255 symbols | 16 symbols | 8-symbol burst errors |

---

## Line Encoding Details

| Enum | Name | Overhead | DC-Balanced | Clock Recovery |
|---|---|---|---|---|
| `LIFI_ENC_NRZ` | NRZ | 0% | ❌ | ❌ |
| `LIFI_ENC_NRZ_I` | NRZ-Inverted | 0% | ❌ | Partial |
| `LIFI_ENC_MANCHESTER` | Manchester | 100% | ✅ | ✅ |
| `LIFI_ENC_DIFF_MANCHESTER` | Differential Manchester | 100% | ✅ | ✅ |
| `LIFI_ENC_4B5B` | 4B5B | 25% | Partial | Partial |
| `LIFI_ENC_8B10B` | 8B10B | 25% | ✅ (RD tracking) | ✅ |
