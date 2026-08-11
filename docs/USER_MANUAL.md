# User Manual

## 1. Building for Target Hardware

OptiLink is platform-agnostic, but pre-configured builds are available for popular microcontrollers.

### STM32 (STM32CubeIDE)

#### TX Firmware
1. Open STM32CubeIDE.
2. Import `TX.V4/` as an existing project.
3. The project is pre-configured for **STM32F412ZG** (Nucleo-144 board).
4. Build → Flash → Open a serial terminal at **115200 baud**.

#### RX Firmware
1. Open STM32CubeIDE.
2. Import `RX.V4/` as an existing project.
3. Build → Flash → The receiver starts in **idle/scan** mode immediately.
4. Open a serial terminal to see the telemetry dashboard.

---

### ESP32 (ESP-IDF)

#### TX Firmware
1. Setup your ESP-IDF environment (e.g., `. ./export.sh`).
2. Create a new ESP-IDF project and copy the `common/` folder into your project's components.
3. Copy `platform/esp32/lifi_hal_esp32.c` and configure it for the TX GPIO pins.
4. Configure the target: `idf.py set-target esp32` (or your specific ESP32 variant).
5. Build and flash the transmitter: `idf.py build flash monitor`.

#### RX Firmware
1. Follow the same component setup as the TX firmware.
2. Configure `platform/esp32/lifi_hal_esp32.c` to read from the ADC connected to your photodiode.
3. Make sure the RX project initializes `RX_MAC_Init()` instead of TX controllers.
4. Build and flash the receiver: `idf.py build flash monitor`.

---

### Arduino IDE (Any compatible board)

#### TX Firmware
1. Copy the `common/` folder contents directly into your Arduino sketch folder.
2. Create a `TX_Main.ino` sketch.
3. Implement the `LIFI_HAL_TX_*` functions using `digitalWrite()` or hardware PWM.
4. Select your board (e.g., Arduino Uno R4 or Teensy 4.0).
5. Click Upload to flash the transmitter.

#### RX Firmware
1. Copy the `common/` folder contents into a separate Arduino sketch folder.
2. Create an `RX_Main.ino` sketch.
3. Implement the `LIFI_HAL_RX_*` functions using `analogRead()` or high-speed ADC polling.
4. Select your receiving board.
5. Click Upload and open the Serial Monitor to view telemetry.

---

### Generic ARM / RTOS Environments

#### TX Firmware
1. Include the `common/` directory in your TX project's Makefile or CMakeLists.
2. Provide a `lifi_hal_arm.c` implementing the hardware timer and GPIO abstractions for transmission.
3. Compile using GCC/Clang with `arm-none-eabi`.
4. Flash using your preferred JTAG/SWD tool (e.g., OpenOCD or J-Link).

#### RX Firmware
1. Include the `common/` directory in your RX project's Makefile or CMakeLists.
2. Implement the ADC and DPLL timing abstractions in `lifi_hal_arm.c` for reception.
3. Compile using GCC/Clang with `arm-none-eabi`.
4. Flash using your preferred JTAG/SWD tool.

---

### FPGA (Soft-Core / HLS)

#### TX Bitstream / Firmware
1. For Xilinx MicroBlaze or Intel Nios II, compile the TX pipeline as a bare-metal C application.
2. To synthesize into RTL, map the `TX_Controller_Send` path using Vivado HLS.
3. Route the output signal to a high-speed FPGA output pin driving the LED.
4. Program the FPGA.

#### RX Bitstream / Firmware
1. Compile the RX pipeline as a bare-metal C application on your soft-core processor.
2. Alternatively, synthesize the DSP receiver block (DPLL, RS-FEC) via Vivado HLS for hardware acceleration.
3. Route the ADC input stream to the FPGA fabric.
4. Program the FPGA.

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
