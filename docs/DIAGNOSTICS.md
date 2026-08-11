# OptiLink v4: Diagnostics & Tuning

Getting an optical link to lock onto a signal in a noisy room is hard. To solve this, OptiLink includes a built-in telemetry dashboard that streams live DPLL and MAC stats over the UART.

## 1. Enabling Diagnostics
The RX node automatically outputs telemetry. In `lifi_config.c`, you can change the format:

```c
// Output format for diagnostics:
// DIAG_FORMAT_TEXT (Human readable terminal)
// DIAG_FORMAT_JSON (For custom web dashboards)
// DIAG_FORMAT_CSV  (For Python pandas / Excel analysis)
```

## 2. Text Format Output
By default, you will see something like this on your UART terminal (at 115200 baud):

```text
[DIAG] ═══════════════════════════════════════
  SNR     : +18.6 dB
  AGC     : 6.55  |  Envelope: 796.50
  DPLL    : LOCKED  |  Phase Err: +0.0124
  Frames  : OK=12  CRC_Fail=0
  Bytes   : 288 RX
  AMC     : [3] FAST
[DIAG] ═══════════════════════════════════════
```

### What do these mean?
*   **SNR**: Signal-to-Noise Ratio. Anything above `+5.0 dB` should be perfectly decodable. Below `+2.0 dB`, the AMC will likely drop down to the `ROBUST` mode to increase FEC.
*   **AGC**: Automatic Gain Control multiplier. If this is very high (e.g., `500.0`), your photodiode is barely seeing the LED. If it's very low (e.g., `0.1`), the receiver is saturated.
*   **DPLL Phase Err**: The fractional timing error from the Gardner TED. When locked, this should hover near `0.0`. If this is wildly fluctuating, the loop filter isn't catching the clock.
*   **AMC**: The current mode (dictated by the transmitter).

## 3. Tuning the DPLL
If the DPLL is struggling to lock (failing to transition from `UNLOCKED` to `LOCKED`), you need to tune the PI loop filter constants in `lifi_config.c`:

```c
cfg->dpllKp = 0.005f;   // Proportional gain
cfg->dpllKi = 0.0001f;  // Integral gain
```

*   **Increase Kp** if the DPLL takes too long to lock (sluggish response).
*   **Decrease Kp** if the DPLL is jittery or bouncing around the zero-crossing.
*   **Increase Ki** if there is a permanent phase offset (e.g., if the transmitter's crystal oscillator is slightly faster/slower than the receiver's).

The easiest way to tune this is to set the output to `DIAG_FORMAT_CSV`, run the transmitter continuously, capture the CSV on your PC, and plot the `Phase Err` over time.
