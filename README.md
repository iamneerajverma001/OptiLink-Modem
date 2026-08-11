# OptiLink Modem v4.0

<div align="center">
  <img src="assets/hero_banner.svg" alt="OptiLink Modem v4.0" width="100%">

  <br/>

  ![License](https://img.shields.io/badge/License-Non--Commercial-red?style=flat-square)
  ![Language](https://img.shields.io/badge/Language-C99-informational?style=flat-square)
  ![Platform](https://img.shields.io/badge/Platform-STM32%20%7C%20ESP32%20%7C%20x86-brightgreen?style=flat-square)
  ![Tests](https://img.shields.io/badge/Pipeline%20Test-20%2F20%20Pass-success?style=flat-square)
  ![AMC](https://img.shields.io/badge/AMC-Simplex%20Dynamic-blueviolet?style=flat-square)

  [**🌐 View Digital Twin Live Simulation**](https://example.com/digital-twin-placeholder)

  **A production-ready, software-defined optical modem with dynamic Adaptive Modulation & Coding.**
  <br/>Built for visible light communication (VLC), free-space optical (FSO), and fiber links.
</div>

---

## Table of Contents

- [Why I Built This](#-why-i-built-this)
- [Architecture](#-architecture)
- [Repository Structure](#-repository-structure)
- [Quick Start (x86 Simulation)](#-quick-start-x86-simulation)
- [Supported Configurations](#-supported-configurations)
- [Mode Selection Guide](#-mode-selection-guide)
- [Telemetry & Diagnostics](#-telemetry--diagnostics)
- [Porting to Your Hardware](#-porting-to-your-hardware)
- [API Quick Reference](#-api-quick-reference)
- [Testing & Verification](#-testing--verification)
- [Documentation](#-documentation)
- [License](#-license)

---

## 📖 Why I Built This

Most Li-Fi implementations I found were rigid — hardcoded modulation, single MCU, no error correction. If you changed the channel or the microcontroller, you had to rewrite everything.

I wanted a modem where:
- **The core math compiles anywhere** — STM32, ESP32, Raspberry Pi, or a plain x86 PC for simulation. Zero hardware dependencies in the DSP stack.
- **The link adapts on its own** — The transmitter encodes the modulation, line coding, and FEC into a single header byte. The receiver reads it and reconfigures its entire pipeline per-frame. No back-channel needed.
- **Every configuration is mathematically verified** — Not just "it compiles". I run a simulation across all 20 combinations of encoding and FEC and validate the output byte-by-byte.

---

## 🏗 Architecture

### TX Pipeline — Data to Light

Every byte you send goes through this chain before hitting the LED:

<div align="center">
  <img src="assets/tx_pipeline.svg" alt="TX Pipeline" width="100%">
</div>

> **Fragmenter** splits large messages → **Frame Builder** adds sync word, header, CRC → **FEC** adds parity → **Interleaver** scatters bits against burst errors → **Line Encoder** applies 8B10B/4B5B/Manchester → **Modulator** maps to OOK/PPM/VPPM symbols → **LED fires**.

### RX Pipeline — Light to Data

The receiver is fully asynchronous. It locks onto the signal, reads the header, and self-configures:

<div align="center">
  <img src="assets/rx_pipeline.svg" alt="RX Pipeline" width="100%">
</div>

> **Photodiode** → **DSP/DPLL** recovers clock (Gardner TED) → **Sync** correlates against the Barker-like word → **AMC Header** extracts MOD/ENC/FEC and reconfigures downstream stages → **Demod** → **Line Decode** → **De-Interleave** → **FEC Decode** → **MAC validates CRC** → **Payload delivered**.

### Frame Format

<div align="center">
  <img src="assets/frame_format.svg" alt="Frame Format" width="85%">
</div>

The 1-byte **AMC header** is what makes simplex adaptation possible. The TX packs `[MOD:3 | ENC:3 | FEC:2]` into it. The RX extracts these fields and reconfigures its demodulator, line codec, and FEC decoder on every single frame — no negotiation, no handshake.

### How Simplex AMC Works

<div align="center">
  <img src="assets/amc_negotiation.svg" alt="Simplex AMC" width="75%">
</div>

---

## 📁 Repository Structure

```
OptiLink-Modem/
├── common/                    # Platform-agnostic core library
│   ├── lifi_protocol.h        #   Protocol constants (sync word, enums, frame sizes)
│   ├── lifi_config.c/h        #   Runtime configuration (AMC modes, DPLL gains)
│   ├── lifi_frame.c/h         #   Frame builder & parser (header, CRC, packing)
│   ├── lifi_fec.c/h           #   FEC: Hamming(7,4), RS(15,11), RS(255,239)
│   ├── lifi_interleave.c/h    #   Block interleaver / de-interleaver
│   ├── lifi_line_codec.c/h    #   Line coding: NRZ, Manchester, 4B5B, 8B10B
│   ├── lifi_modulation.c/h    #   Baseband: OOK, PPM, VPPM
│   ├── lifi_crc.c/h           #   CRC-16 (CCITT)
│   ├── lifi_codec_table.h     #   8B10B lookup tables (5B6B + 3B4B, ±RD)
│   └── lifi_hal.h             #   Hardware Abstraction Layer interface
│
├── TX.V4/                     # Transmitter firmware (STM32F412 reference)
│   └── Core/
│       ├── Inc/               #   tx_controller.h, tx_fragment.h, tx_hw.h
│       └── Src/               #   tx_controller.c, tx_fragment.c, tx_hw.c
│
├── RX.V4/                     # Receiver firmware (STM32F412 reference)
│   └── Core/
│       ├── Inc/               #   rx_amc.h, rx_demod.h, rx_dpll.h, rx_dsp.h, ...
│       └── Src/               #   rx_amc.c, rx_demod.c, rx_dpll.c, rx_mac.c, ...
│
├── platform/                  # HAL implementations per target
│   ├── stm32f4/               #   lifi_hal_stm32f4.c
│   ├── esp32/                 #   lifi_hal_esp32.c
│   ├── rpi/                   #   lifi_hal_rpi.c
│   └── x86/                   #   lifi_hal_x86.c (simulation stubs)
│
├── x86_sim/                   # x86 headless simulation suite
│   ├── CMakeLists.txt          #   CMake build (MinGW / GCC)
│   └── x86_sim_main.c         #   Runs all 20 ENC×FEC combos
│
├── assets/                    # SVG visuals for documentation
├── docs/                      # In-depth technical documentation
├── cmake/                     # Cross-platform CMake helpers
├── SIMULATION_RESULTS.txt     # Full 20/20 verification log
├── LICENSE                    # MIT
└── README.md                  # ← You are here
```

---

## 🚀 Quick Start (x86 Simulation)

You can verify the entire modem pipeline on your PC without any hardware:

```bash
# 1. Clone the repo
git clone https://github.com/<your-username>/OptiLink-Modem.git
cd OptiLink-Modem

# 2. Build the simulation (requires CMake + GCC/MinGW)
cd x86_sim
cmake -G "MinGW Makefiles" -B build    # Windows
# cmake -B build                       # Linux / macOS
cmake --build build

# 3. Run all 20 pipeline configurations
./build/sim_v4
```

Expected output:
```
Starting OptiLink x86 Unified Pipeline Simulation Suite...
=================================================================
Testing: ENC=0, FEC=0  → [PASS] Message Received: 'OptiLink'
Testing: ENC=0, FEC=1  → [PASS] Message Received: 'OptiLink'
...
Testing: ENC=5, FEC=3  → [PASS]
=================================================================
SIMULATION COMPLETE: 20 PASS, 0 FAIL
```

---

## 🛠 Supported Configurations

OptiLink lets you mix and match these dynamically. The TX encodes the selection into the header; the RX auto-adapts.

| Category | Options | Trade-off |
|---|---|---|
| **Modulation** | OOK · 2-PPM · 4-PPM · VPPM · Manchester-OOK | Throughput ↔ Power efficiency |
| **Line Coding** | NRZ · NRZ-I · Manchester · Diff-Manchester · 4B5B · 8B10B | Bandwidth ↔ DC-balance / clock recovery |
| **FEC** | None · Hamming(7,4) · RS(15,11) · RS(255,239) | Overhead ↔ Error correction capability |

---

## 🎛 Mode Selection Guide

Not sure which configuration to use? Here is the engineering reasoning:

**Modulation:**
- **OOK** — Simplest, highest throughput. Use for fiber or dark, short FSO links.
- **VPPM** — IEEE 802.15.7 compliant. Adjust LED brightness independently of data rate. Use when the TX is also room lighting.
- **4-PPM / 8-PPM** — Better power efficiency than OOK. Use in high ambient light (sunlight) environments.

**Line Coding:**
- **NRZ / NRZ-I** — 100% bandwidth efficient but no DC-balance. Only for short bursts or external clock.
- **Manchester** — 50% efficient but guarantees a clock edge every bit. Ideal for AC-coupled (capacitive) receivers.
- **4B5B** — 80% efficient, breaks up long runs. Good general-purpose choice.
- **8B10B** — Gold standard (PCIe, Gigabit Ethernet). Rigorous running-disparity tracking. Use for reliable long-distance FSO where DC wander causes bit-slips.

**FEC:**
- **None** — Zero overhead. Pristine channels only (direct fiber).
- **Hamming(7,4)** — Fast, single-bit correction. Good when processing power is constrained.
- **Reed-Solomon** — Block-based burst error correction. Someone's hand blocking the beam for 50ms? RS handles it.

---

## 📊 Telemetry & Diagnostics

OptiLink provides three layers of real-time observability:

**1. Serial Dashboard** (`rx_diag.c`) — Non-blocking UART stream with live metrics:
```
[DIAG] ═══════════════════════════════════════
  SNR     : +18.6 dB
  AGC     : 6.55  |  Envelope: 796.50
  DPLL    : LOCKED  |  Phase Err: +0.0124
  Frames  : OK=12  CRC_Fail=0
  AMC     : [3] FAST
[DIAG] ═══════════════════════════════════════
```

**2. Inline Events** — Lightweight hooks: `[SYNC ACQUIRED]`, `[HEADER DECODED: MOD=1, ENC=5]`, `[PAYLOAD EXTRACTED]`.

**3. Deep Debug Tracing** — Enable with `LiFi_Config_SetDebug(1)`. Dumps raw ADC captures, FEC syndrome calculations, and disparity flips. Use during board bring-up or x86 simulation only.

> 📘 See [`docs/DIAGNOSTICS.md`](docs/DIAGNOSTICS.md) for tuning the DPLL loop filter.

---

## 🔌 Porting to Your Hardware

The entire `common/` library is platform-agnostic C99. To port OptiLink to a new MCU, implement the 6 functions defined in [`common/lifi_hal.h`](common/lifi_hal.h):

```c
// System
void     LIFI_HAL_Init(void);
uint32_t LIFI_HAL_GetTickMs(void);
void     LIFI_HAL_DelayMs(uint32_t ms);

// TX — drive the LED via a hardware timer ISR
void     LIFI_HAL_TX_Init(uint32_t bitrate);
void     LIFI_HAL_TX_SetSymbol(uint8_t bit);

// RX — sample the photodiode ADC
void     LIFI_HAL_RX_Init(uint32_t sampleRate);
uint8_t  LIFI_HAL_RX_GetSamples(uint16_t *buf);
```

Reference implementations are in `platform/`:

| Target | File |
|---|---|
| STM32F4 | [`platform/stm32f4/lifi_hal_stm32f4.c`](platform/stm32f4/lifi_hal_stm32f4.c) |
| ESP32 | [`platform/esp32/lifi_hal_esp32.c`](platform/esp32/lifi_hal_esp32.c) |
| Raspberry Pi | [`platform/rpi/lifi_hal_rpi.c`](platform/rpi/lifi_hal_rpi.c) |
| x86 (Sim) | [`platform/x86/lifi_hal_x86.c`](platform/x86/lifi_hal_x86.c) |

> 📘 Full step-by-step guide: [`docs/PORTING_GUIDE.md`](docs/PORTING_GUIDE.md)

---

## 📚 API Quick Reference

### Transmitter
```c
LIFI_CONFIG_V4 cfg;
LiFi_Config_V4_Init(&cfg);
cfg.bitrate = 10000;
TX_Controller_Init(&cfg);

// Dynamically set modulation, encoding, and FEC
TX_Controller_SetMode(LIFI_MOD_OOK, LIFI_ENC_8B10B, LIFI_FEC_RS1511);

// Send data — the pipeline handles fragmentation, framing, and encoding
uint8_t msg[] = "Hello World!";
TX_Controller_Send(msg, sizeof(msg));
```

### Receiver
```c
RX_MAC_Init();

// This callback fires asynchronously when a valid frame arrives
void RX_MAC_PayloadReadyCallback(const uint8_t *payload, uint16_t len) {
    // payload contains "Hello World!"
    // The RX automatically decoded 8B10B + RS FEC based on the header
}
```

---

## ✅ Testing & Verification

The `x86_sim/` suite runs the **complete TX→RX pipeline** in software across all 20 permutations of line coding × FEC. It validates that the output bytes match the input bytes after going through the full encode→decode chain.

| Encoding | FEC=None | Hamming | RS(15,11) | RS(255,239) |
|---|:---:|:---:|:---:|:---:|
| NRZ | ✅ | ✅ | ✅ | ✅ |
| NRZ-I | ✅ | ✅ | ✅ | ✅ |
| Manchester | ✅ | ✅ | ✅ | ✅ |
| 4B5B | ✅ | ✅ | ✅ | ✅ |
| 8B10B | ✅ | ✅ | ✅ | ✅ |

**Result: 20/20 PASS** — See [`SIMULATION_RESULTS.txt`](SIMULATION_RESULTS.txt) for the full log.

---

## 📘 Documentation

| Document | Description |
|---|---|
| [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) | Deep dive: DPLL, Gardner TED, Simplex AMC, frame format |
| [`docs/HARDWARE.md`](docs/HARDWARE.md) | Hardware architecture, signal model, timing math |
| [`docs/PORTING_GUIDE.md`](docs/PORTING_GUIDE.md) | Step-by-step HAL implementation for new MCUs |
| [`docs/CONFIGURATION.md`](docs/CONFIGURATION.md) | All tunable parameters (DPLL gains, FEC modes, thresholds) |
| [`docs/DIAGNOSTICS.md`](docs/DIAGNOSTICS.md) | Telemetry dashboard, DPLL tuning, output formats |
| [`docs/USER_MANUAL.md`](docs/USER_MANUAL.md) | Build, flash, and run guide for STM32 and x86 |

---

## License

Academic and Non-Commercial Research License — Copyright (c) 2026 Neeraj. Commercial use and distribution require explicit permission. See [`LICENSE`](LICENSE).

---

<div align="center">
  <sub>Designed and built by <strong>Neeraj</strong> — ECE, IIT Jodhpur</sub>
</div>
