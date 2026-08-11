# OptiLink v4: Architecture Deep Dive

This document breaks down the core architecture of the OptiLink Modem. If you are reading this, you probably want to know *how* we achieve reliable 400bps+ data transfer over light without a dedicated clock line.

## 1. The Unified Pipeline
The biggest architectural shift in v4 was decoupling the modem logic from the hardware (STM32/ESP32). We achieved this by wrapping all hardware interactions behind a lightweight, 6-function `LIFI_HAL`. 

Because of this, the core algorithms (`RX_DSP`, `RX_DPLL`, `RX_MAC`) compile exactly the same on an STM32F4 as they do on a desktop x86 PC. This allows us to inject synthetic noise into the PC simulation and mathematically prove the DPLL locks before ever flashing a microcontroller.

## 2. Software Clock Recovery (The DPLL)
Optical systems normally suffer from extreme jitter. Since we don't have a shared clock wire, the receiver has to extract the timing from the light pulses themselves.

I implemented a **Gardner Timing Error Detector (TED)**. 
Unlike early/late gate synchronizers, the Gardner TED is *non-data-aided*. It doesn't care if the bit is a 1 or a 0; it only cares about the zero-crossings.

1. **AGC & DC Block**: The optical signal goes through a DC blocking filter (to remove ambient sunlight) and an AGC (Automatic Gain Control) to normalize the amplitude to `±2048`.
2. **TED Error Calculation**: We sample at twice the baud rate (`samplesPerBit = 32`, `samplesPerHalfBit = 16`). We take an on-time sample (`xCurr`), a previous on-time sample (`xPrev`), and a mid-point sample (`xMid`). 
   The error is: `e = xMid * (xCurr - xPrev)`.
3. **PI Loop Filter**: The error `e` is fed into a Proportional-Integral (PI) filter using constants `Kp` and `Ki`. This filters out high-frequency noise and drives an NCO (Numerically Controlled Oscillator) to slightly advance or retard the sampling window.

## 3. Simplex Adaptive Modulation and Coding (AMC)
Most AMC systems are **duplex**—the receiver tells the transmitter to slow down when SNR drops. OptiLink is **simplex** (one-way). So how does it adapt?

The Transmitter decides the mode (Emergency, Robust, Balanced, Fast, Maximum) based on internal logic. It dynamically changes its line encoding (e.g., NRZ vs Manchester) and FEC (Forward Error Correction). 
It encodes this mode into a highly robust **fixed-frame header** (which is always transmitted at the lowest baseline speed).

The Receiver `RX_MAC` intercepts the Sync Word, reads the header, and **on-the-fly reconfigures its own demodulator** to match the mode specified by the TX. This ensures a seamless gear-shift without ever sending a packet back.

## 4. Frame Format (Mode A - Fixed)
```text
[Preamble: 4B] [Sync: 4B] [Hdr: 1B] [Seq: 1B] [PayLen: 1B] [Payload: Variable] [CRC16: 2B]
```
- **Preamble**: `0xAAAAAAAA` (Alternating bits to give the DPLL time to lock).
- **Sync**: `0xA5996A66` (High autocorrelation Barker-like sequence).
- **Header**: Packs the Modulation, Encoding, and FEC indices.
- **CRC-16**: Calculated over the Sync, Header, Sequence, Length, and Payload to guarantee absolute data integrity.
