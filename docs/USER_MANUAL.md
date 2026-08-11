# User Manual

## 1. Building for Target Hardware

OptiLink is platform-agnostic, but pre-configured builds are available for popular microcontrollers.

### STM32 (STM32CubeIDE)
**TX / RX Firmware:**
1. Open STM32CubeIDE.
2. Import `TX.V4/` or `RX.V4/` as an existing project.
3. Pre-configured for **STM32F412ZG** (Nucleo-144 board).
4. Build → Flash → Open a serial terminal at **115200 baud**.

### ESP32 (ESP-IDF)
**TX / RX Firmware:**
1. Setup ESP-IDF environment (`. ./export.sh`).
2. Copy `common/` and the `platform/esp32/lifi_hal_esp32.c` into a new ESP-IDF project component.
3. Configure target: `idf.py set-target esp32` (or esp32s3).
4. Build and flash: `idf.py build flash monitor`.

### Arduino IDE (Any compatible board)
1. Copy the `common/` folder contents into your Arduino sketch folder.
2. Create your own `.ino` file and implement the 6 `LIFI_HAL_*` functions (e.g., using `analogRead()` for RX and `digitalWrite()` for TX).
3. Select your board (e.g., Arduino Uno R4 or Teensy 4.0) and click Upload.
4. *Note: For high data rates, hardware timers are recommended over the standard Arduino API.*

### Generic ARM / RTOS Environments
1. Include the `common/` directory in your Makefile or CMakeLists.
2. Provide a `lifi_hal_arm.c` implementing the hardware abstractions (timers, ADCs, GPIO).
3. The core math uses standard C99 (`stdint.h`, `math.h`), ensuring compilation across GCC/Clang with `arm-none-eabi`.

### FPGA (Soft-Core / HLS)
1. For Xilinx MicroBlaze or Intel Nios II, OptiLink compiles directly as a bare-metal C application.
2. To synthesize the DSP pipeline (e.g., DPLL, RS-FEC) directly into RTL, use Vivado HLS. The pipeline architecture is strictly bounded and suitable for hardware acceleration.

### Wiring
- **TX board**: Connect an LED or laser diode to the configured GPIO pin (see your platform's `tx_hw.c` or HAL).
- **RX board**: Connect a photodiode to the ADC input pin (see your platform's `rx_hw.c` or HAL).
- **UART**: Both boards output diagnostics on the default serial port at 115200 baud.

---

## 2. Building the x86 Simulation

No hardware needed. This runs the full TX→RX pipeline on your PC.

```bash
cd x86_sim
cmake -G "MinGW Makefiles" -B build    # Windows (MinGW)
# cmake -B build                       # Linux / macOS (GCC)
cmake --build build
./build/sim_v4                          # Runs all 20 configurations
```

---

## 3. Running the Modem

### Transmitting
1. Power on the TX board.
2. The firmware waits for data on UART. Type a message and press Enter.
3. The message is fragmented, framed, encoded, and transmitted as optical pulses.
4. Terminal output:
```
[TX] Sending 12 bytes, Mode: OOK+8B10B+RS1511
[TX] Frame 0/1 sent (128 symbols)
[TX] Transmission complete.
```

### Receiving
1. Power on the RX board. It immediately begins scanning for the sync word.
2. When it locks onto a transmission, the telemetry dashboard activates:
```
[DIAG] ═══════════════════════════════════════
  SNR     : +18.6 dB
  DPLL    : LOCKED  |  Phase Err: +0.0124
  Frames  : OK=1    CRC_Fail=0
  AMC     : OOK + 8B10B + RS(15,11)
[DIAG] ═══════════════════════════════════════
[RX] Payload: "Hello World!"
```

---

## 4. Changing Modes at Runtime

The transmitter can change its modulation, line coding, and FEC at any time:

```c
// Switch to Manchester encoding with Hamming FEC for a noisy link
TX_Controller_SetMode(LIFI_MOD_OOK, LIFI_ENC_MANCHESTER, LIFI_FEC_HAMMING74);

// Switch to 8B10B + Reed-Solomon for maximum reliability
TX_Controller_SetMode(LIFI_MOD_OOK, LIFI_ENC_8B10B, LIFI_FEC_RS25523);
```

The receiver automatically adapts — no code change needed on the RX side.

---

## 5. Troubleshooting

| Symptom | Likely Cause | Fix |
|---|---|---|
| RX never acquires sync | LED too far or too dim | Move closer, increase LED drive current |
| DPLL shows `UNLOCKED` | Timing gain too low | Increase `cfg->dpllKp` (see `docs/DIAGNOSTICS.md`) |
| CRC failures but sync works | Mismatched FEC or encoding | Verify both TX and RX use the same firmware version |
| Garbled payload | Ambient light interference | Use Manchester or 8B10B encoding for DC-balance |
