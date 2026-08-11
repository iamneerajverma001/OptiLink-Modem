# Porting Guide: Bringing OptiLink to Your MCU

OptiLink v4 was specifically designed so that porting it to a new microcontroller takes less than an hour. The entire core (`TX.V4/`, `RX.V4/`, `common/`) is 100% platform-agnostic standard C99.

To port OptiLink to a new MCU (e.g., ESP32, Arduino, RP2040), you only need to implement the 6 functions defined in `lifi_hal.h`.

## 1. Create your HAL file
Create a new file (e.g., `platform/esp32/lifi_hal_esp32.c`) and include `"lifi_hal.h"`.

## 2. Implement the Timing/System Functions
```c
// Initialize any system-wide clocks or peripherals
void LIFI_HAL_Init(void) { ... }

// Return a monotonic millisecond counter
uint32_t LIFI_HAL_GetTickMs(void) { return esp_timer_get_time() / 1000; }

// Delay execution
void LIFI_HAL_DelayMs(uint32_t ms) { vTaskDelay(ms / portTICK_PERIOD_MS); }
```

## 3. Implement the TX (Transmitter) Functions
The transmitter relies on a hardware timer interrupting at the Symbol Rate.
```c
// Initialize a hardware timer to interrupt at `bitrate` Hz
void LIFI_HAL_TX_Init(uint32_t bitrate) { ... }

// Set the LED GPIO high or low
void LIFI_HAL_TX_SetSymbol(uint8_t bit) {
    gpio_set_level(LED_PIN, bit);
}

// Start and stop the hardware timer
void LIFI_HAL_TX_EnableClock(void) { ... }
void LIFI_HAL_TX_DisableClock(void) { ... }
```
**Important:** Inside your timer ISR, you must call `TX_Controller_Tick()`.

## 4. Implement the RX (Receiver) Functions
The receiver relies on an ADC sampling the photodiode at exactly `12.8 kHz` (or whatever `LIFI_DEFAULT_ADC_RATE` is configured to).

```c
// Initialize the ADC and DMA
void LIFI_HAL_RX_Init(uint32_t sampleRate) { ... }
void LIFI_HAL_RX_Start(void) { ... }
void LIFI_HAL_RX_Stop(void) { ... }

// Fetch the latest block of ADC samples. This can block until data is ready.
uint8_t LIFI_HAL_RX_GetSamples(uint16_t *buf) {
    // Wait for DMA half-transfer or complete-transfer flag
    // Copy LIFI_HAL_RX_BLOCK_SIZE samples into `buf`
    return 1;
}
```

## 5. UART (Optional, for Diagnostics)
If you want to view telemetry or the JSON dashboard:
```c
void LIFI_HAL_UART_Init(uint32_t baud) { ... }
void LIFI_HAL_UART_Print(const char *str) { printf("%s", str); }
uint8_t LIFI_HAL_UART_ReadByte(uint8_t *byte) { /* Non-blocking read */ }
```

That's it! Compile the HAL with the core library, and you have a working optical modem.
