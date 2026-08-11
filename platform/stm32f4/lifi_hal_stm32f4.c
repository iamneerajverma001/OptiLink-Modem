/**
 * @file    lifi_hal_stm32f4.c
 * @brief   OptiLink HAL — STM32F4xx implementation
 *
 * Hardware mapping:
 *   TX LED/laser → PA5  (GPIO push-pull, very-high speed)
 *   RX photodiode → PA0 (ADC1 CH0, 12-bit, DMA circular)
 *   Bit-clock timer → TIM2 (APB1 = 100 MHz)
 *   Debug UART → USART2 (PA2=TX, PA3=RX)
 *
 * To retarget within STM32F4 (different pins/timer):
 *   Change only the #define block below.
 *
 * Copyright (c) 2026 Neeraj — OptiLink Modem Project (IIT Jodhpur)
 * SPDX-License-Identifier: MIT
 */

#include "lifi_hal.h"
#include "stm32f4xx_hal.h"
#include <string.h>

/* ══════════════════════════════════════════════════════
 * ↓↓↓  ONLY EDIT THIS BLOCK TO RETARGET WITHIN STM32  ↓↓↓
 * ══════════════════════════════════════════════════════ */
#define TX_GPIO_PORT        GPIOA
#define TX_GPIO_PIN         GPIO_PIN_5
#define RX_ADC_INSTANCE     ADC1
#define RX_ADC_CHANNEL      ADC_CHANNEL_0
#define RX_ADC_GPIO_PORT    GPIOA
#define RX_ADC_GPIO_PIN     GPIO_PIN_0
#define RX_DMA_INSTANCE     DMA2_Stream0
#define RX_DMA_CHANNEL      DMA_CHANNEL_0
#define RX_DMA_IRQ          DMA2_Stream0_IRQn
#define TX_TIMER            TIM2
#define TX_TIMER_IRQ        TIM2_IRQn
#define TX_APB1_CLK_HZ      100000000UL
#define UART_INSTANCE       USART2
#define UART_BAUD_DEFAULT   115200
/* ↑↑↑  END OF RETARGET BLOCK  ↑↑↑ */

/* ── Internal handles ─────────────────────────────────── */
static TIM_HandleTypeDef  s_tim;
static ADC_HandleTypeDef  s_adc;
static DMA_HandleTypeDef  s_dma;
static UART_HandleTypeDef s_uart;

static volatile uint8_t  s_txClockFlag = 0;
static uint16_t          s_dmaBuf[LIFI_HAL_RX_BLOCK_SIZE * 2];
static uint16_t          s_staging[LIFI_HAL_RX_BLOCK_SIZE];
static volatile uint8_t  s_rxReady = 0;

/* ════════════════════════════════════════════════════════
 * COMMON
 * ════════════════════════════════════════════════════════ */
void LIFI_HAL_Init(void)
{
    HAL_Init();
    /* Clock config: 100 MHz from HSE — same as TX.V4/RX.V4 main.c */
    RCC_OscInitTypeDef osc = {0};
    RCC_ClkInitTypeDef clk = {0};
    __HAL_RCC_PWR_CLK_ENABLE();
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);
    osc.OscillatorType = RCC_OSCILLATORTYPE_HSE;
    osc.HSEState       = RCC_HSE_ON;
    osc.PLL.PLLState   = RCC_PLL_ON;
    osc.PLL.PLLSource  = RCC_PLLSOURCE_HSE;
    osc.PLL.PLLM = 8; osc.PLL.PLLN = 200;
    osc.PLL.PLLP = RCC_PLLP_DIV2; osc.PLL.PLLQ = 7;
    HAL_RCC_OscConfig(&osc);
    clk.ClockType      = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK|
                          RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
    clk.SYSCLKSource   = RCC_SYSCLKSOURCE_PLLCLK;
    clk.AHBCLKDivider  = RCC_SYSCLK_DIV1;
    clk.APB1CLKDivider = RCC_HCLK_DIV2;
    clk.APB2CLKDivider = RCC_HCLK_DIV1;
    HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_3);
}

uint32_t LIFI_HAL_GetTickMs(void)  { return HAL_GetTick(); }
void     LIFI_HAL_DelayMs(uint32_t ms) { HAL_Delay(ms); }

/* ════════════════════════════════════════════════════════
 * UART
 * ════════════════════════════════════════════════════════ */
void LIFI_HAL_UART_Init(uint32_t baud)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    GPIO_InitTypeDef gp = {0};
    gp.Pin       = GPIO_PIN_2 | GPIO_PIN_3;
    gp.Mode      = GPIO_MODE_AF_PP;
    gp.Pull      = GPIO_NOPULL;
    gp.Speed     = GPIO_SPEED_FREQ_VERY_HIGH;
    gp.Alternate = GPIO_AF7_USART2;
    HAL_GPIO_Init(GPIOA, &gp);

    __HAL_RCC_USART2_CLK_ENABLE();
    s_uart.Instance          = UART_INSTANCE;
    s_uart.Init.BaudRate     = baud;
    s_uart.Init.WordLength   = UART_WORDLENGTH_8B;
    s_uart.Init.StopBits     = UART_STOPBITS_1;
    s_uart.Init.Parity       = UART_PARITY_NONE;
    s_uart.Init.Mode         = UART_MODE_TX_RX;
    s_uart.Init.HwFlowCtl    = UART_HWCONTROL_NONE;
    s_uart.Init.OverSampling = UART_OVERSAMPLING_16;
    HAL_UART_Init(&s_uart);
}

void LIFI_HAL_UART_Print(const char *str)
{
    if (!str) return;
    uint16_t len = 0;
    while (str[len]) len++;
    HAL_UART_Transmit(&s_uart, (uint8_t*)str, len, 200);
}

uint8_t LIFI_HAL_UART_ReadByte(uint8_t *byte)
{
    return (HAL_UART_Receive(&s_uart, byte, 1, 0) == HAL_OK) ? 1u : 0u;
}

/* ════════════════════════════════════════════════════════
 * TX
 * ════════════════════════════════════════════════════════ */
void LIFI_HAL_TX_Init(uint32_t bitrate)
{
    /* GPIO */
    __HAL_RCC_GPIOA_CLK_ENABLE();
    GPIO_InitTypeDef gp = {0};
    gp.Pin   = TX_GPIO_PIN;
    gp.Mode  = GPIO_MODE_OUTPUT_PP;
    gp.Pull  = GPIO_NOPULL;
    gp.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    HAL_GPIO_Init(TX_GPIO_PORT, &gp);
    HAL_GPIO_WritePin(TX_GPIO_PORT, TX_GPIO_PIN, GPIO_PIN_RESET);

    /* Timer */
    __HAL_RCC_TIM2_CLK_ENABLE();
    s_tim.Instance               = TX_TIMER;
    s_tim.Init.Prescaler         = 0;
    s_tim.Init.CounterMode       = TIM_COUNTERMODE_UP;
    s_tim.Init.Period            = (TX_APB1_CLK_HZ / bitrate) - 1u;
    s_tim.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1;
    s_tim.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
    HAL_TIM_Base_Init(&s_tim);
    HAL_NVIC_SetPriority(TX_TIMER_IRQ, 5, 0);
    HAL_NVIC_EnableIRQ(TX_TIMER_IRQ);
}

void LIFI_HAL_TX_SetSymbol(uint8_t bit)
{
    HAL_GPIO_WritePin(TX_GPIO_PORT, TX_GPIO_PIN,
                      bit ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

void LIFI_HAL_TX_EnableClock(void)  { HAL_TIM_Base_Start_IT(&s_tim); }
void LIFI_HAL_TX_DisableClock(void)
{
    HAL_TIM_Base_Stop_IT(&s_tim);
    LIFI_HAL_TX_SetSymbol(0);
}

uint8_t LIFI_HAL_TX_ClockFired(void)
{
    if (s_txClockFlag) { s_txClockFlag = 0; return 1u; }
    return 0u;
}

/* Called from TIM2_IRQHandler → HAL_TIM_PeriodElapsedCallback */
void LIFI_HAL_TX_ISR_Callback(void) { s_txClockFlag = 1u; }

/* ════════════════════════════════════════════════════════
 * RX
 * ════════════════════════════════════════════════════════ */
void LIFI_HAL_RX_Init(uint32_t sampleRate)
{
    (void)sampleRate;
    /* GPIO PA0 — analog */
    __HAL_RCC_GPIOA_CLK_ENABLE();
    GPIO_InitTypeDef gp = {0};
    gp.Pin  = RX_ADC_GPIO_PIN;
    gp.Mode = GPIO_MODE_ANALOG;
    gp.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(RX_ADC_GPIO_PORT, &gp);

    /* DMA */
    __HAL_RCC_DMA2_CLK_ENABLE();
    s_dma.Instance                 = RX_DMA_INSTANCE;
    s_dma.Init.Channel             = RX_DMA_CHANNEL;
    s_dma.Init.Direction           = DMA_PERIPH_TO_MEMORY;
    s_dma.Init.PeriphInc           = DMA_PINC_DISABLE;
    s_dma.Init.MemInc              = DMA_MINC_ENABLE;
    s_dma.Init.PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD;
    s_dma.Init.MemDataAlignment    = DMA_MDATAALIGN_HALFWORD;
    s_dma.Init.Mode                = DMA_CIRCULAR;
    s_dma.Init.Priority            = DMA_PRIORITY_HIGH;
    s_dma.Init.FIFOMode            = DMA_FIFOMODE_DISABLE;
    HAL_DMA_Init(&s_dma);
    HAL_NVIC_SetPriority(RX_DMA_IRQ, 6, 0);
    HAL_NVIC_EnableIRQ(RX_DMA_IRQ);

    /* ADC */
    __HAL_RCC_ADC1_CLK_ENABLE();
    s_adc.Instance                   = RX_ADC_INSTANCE;
    s_adc.Init.ClockPrescaler        = ADC_CLOCK_SYNC_PCLK_DIV4;
    s_adc.Init.Resolution            = ADC_RESOLUTION_12B;
    s_adc.Init.ScanConvMode          = DISABLE;
    s_adc.Init.ContinuousConvMode    = ENABLE;
    s_adc.Init.DMAContinuousRequests = ENABLE;
    s_adc.Init.EOCSelection          = ADC_EOC_SINGLE_CONV;
    s_adc.Init.DataAlign             = ADC_DATAALIGN_RIGHT;
    s_adc.Init.NbrOfConversion       = 1;
    HAL_ADC_Init(&s_adc);
    __HAL_LINKDMA(&s_adc, DMA_Handle, s_dma);

    ADC_ChannelConfTypeDef ch = {0};
    ch.Channel      = RX_ADC_CHANNEL;
    ch.Rank         = 1;
    ch.SamplingTime = ADC_SAMPLETIME_3CYCLES;
    HAL_ADC_ConfigChannel(&s_adc, &ch);
}

void LIFI_HAL_RX_Start(void)
{
    s_rxReady = 0;
    HAL_ADC_Start_DMA(&s_adc, (uint32_t*)s_dmaBuf,
                       LIFI_HAL_RX_BLOCK_SIZE * 2);
}

void LIFI_HAL_RX_Stop(void) { HAL_ADC_Stop_DMA(&s_adc); }

uint8_t LIFI_HAL_RX_GetSamples(uint16_t *buf)
{
    if (!s_rxReady) return 0u;
    s_rxReady = 0;
    memcpy(buf, s_staging, LIFI_HAL_RX_BLOCK_SIZE * sizeof(uint16_t));
    return 1u;
}

/* ISR callbacks — internal to HAL layer */
void LIFI_HAL_RX_DMA_Half_Callback(void)
{
    memcpy(s_staging, s_dmaBuf, LIFI_HAL_RX_BLOCK_SIZE * sizeof(uint16_t));
    s_rxReady = 1u;
}
void LIFI_HAL_RX_DMA_Full_Callback(void)
{
    memcpy(s_staging, &s_dmaBuf[LIFI_HAL_RX_BLOCK_SIZE],
           LIFI_HAL_RX_BLOCK_SIZE * sizeof(uint16_t));
    s_rxReady = 1u;
}

/* ════════════════════════════════════════════════════════
 * STM32 HAL Callbacks (Weak overrides)
 * ════════════════════════════════════════════════════════ */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    if (htim->Instance == TX_TIMER) {
        LIFI_HAL_TX_ISR_Callback();
    }
}

void HAL_ADC_ConvHalfCpltCallback(ADC_HandleTypeDef *hadc)
{
    if (hadc->Instance == RX_ADC_INSTANCE) {
        LIFI_HAL_RX_DMA_Half_Callback();
    }
}

void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *hadc)
{
    if (hadc->Instance == RX_ADC_INSTANCE) {
        LIFI_HAL_RX_DMA_Full_Callback();
    }
}
