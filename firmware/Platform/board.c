#include "board.h"
#include "main.h"
#include "tx_stream.h"

extern UART_HandleTypeDef huart2;
static ADC_HandleTypeDef adc;
static bool adc_ready;
static bool initialize_adc(void);
static volatile uint16_t rx_head, rx_tail;
static volatile bool rx_overflow;
static uint8_t rx_byte, rx_ring[256];
static uint32_t rx_times[256], last_rx_time;
static volatile uint32_t rx_losses;
static TxStream tx_stream;

static uint32_t bus_started;

static void delay_us(uint32_t us) {
    uint32_t remaining = us * (SystemCoreClock / 1000000u);
    uint32_t previous = SysTick->VAL;
    while (remaining) {
        uint32_t current = SysTick->VAL;
        uint32_t elapsed = previous >= current ? previous - current : previous + SysTick->LOAD + 1u - current;
        if (elapsed >= remaining) break;
        remaining -= elapsed;
        previous = current;
    }
}
/* The synchronous register exchange owns one deadline, including both STARTs.
 * The peripheral model requires paced TX; RX is clocked by the peripheral. */
typedef enum { TX_REGISTER, TX_DATA, TX_STOP, RX_BEGIN, RX_DATA, RX_STOP, BUS_DONE } BusPhase;
static BusResult bus_transfer(void *context, uint8_t address, uint8_t reg,
                              uint8_t *bytes, size_t count, int read) {
    (void)context;
    if (!bytes || !count || address > 127u || count > (read ? 255u : 254u)) return BUS_ERROR;
    const uint32_t clear = I2C_ICR_STOPCF | I2C_ICR_NACKCF | I2C_ICR_BERRCF |
                           I2C_ICR_ARLOCF | I2C_ICR_OVRCF;
    bus_started = HAL_GetTick();
    I2C1->ICR = clear;
    I2C1->CR2 = ((uint32_t)address << 1) | ((uint32_t)(read ? 1u : count + 1u) << 16) |
                I2C_CR2_AUTOEND | I2C_CR2_START;
    delay_us(120);
    BusPhase phase = TX_REGISTER;
    BusResult result = BUS_OK;
    size_t index = 0;
    while (phase != BUS_DONE) {
        uint32_t flags = I2C1->ISR;
        if (flags & I2C_ISR_NACKF) { result = BUS_NACK; break; }
        if (flags & (I2C_ISR_BERR | I2C_ISR_ARLO | I2C_ISR_OVR)) { result = BUS_ERROR; break; }
        if ((uint32_t)(HAL_GetTick() - bus_started) >= 10u) { result = BUS_TIMEOUT; break; }
        switch (phase) {
        case TX_REGISTER:
            if (flags & I2C_ISR_TXIS) {
                I2C1->TXDR = reg; delay_us(120);
                phase = read ? TX_STOP : TX_DATA;
            }
            break;
        case TX_DATA:
            if (flags & I2C_ISR_TXIS) {
                I2C1->TXDR = bytes[index++]; delay_us(120);
                if (index == count) phase = TX_STOP;
            }
            break;
        case TX_STOP:
            if (flags & I2C_ISR_STOPF) {
                I2C1->ICR = clear; delay_us(120);
                phase = read ? RX_BEGIN : BUS_DONE;
            }
            break;
        case RX_BEGIN:
            I2C1->CR2 = ((uint32_t)address << 1) | ((uint32_t)count << 16) |
                        I2C_CR2_RD_WRN | I2C_CR2_AUTOEND | I2C_CR2_START;
            index = 0; phase = RX_DATA;
            break;
        case RX_DATA:
            if (flags & I2C_ISR_RXNE) {
                bytes[index++] = (uint8_t)I2C1->RXDR;
                if (index == count) phase = RX_STOP;
            }
            break;
        case RX_STOP:
            if (flags & I2C_ISR_STOPF) { delay_us(120); phase = BUS_DONE; }
            break;
        case BUS_DONE: break;
        }
    }
    if (result != BUS_OK || (I2C1->ISR & I2C_ISR_BUSY)) {
        I2C1->CR2 |= I2C_CR2_STOP;
        I2C1->CR1 &= ~I2C_CR1_PE;
        I2C1->CR1 |= I2C_CR1_PE;
    }
    I2C1->ICR = clear;
    I2C1->CR2 = 0;
    return result;
}
SensorBus board_sensor_bus(void) { return (SensorBus){NULL, bus_transfer}; }

/* Called with interrupts masked (or from the UART ISR). A record is only
 * visible after it has been fully copied into the stream. */
static bool uart_begin(void *context, const uint8_t *data, size_t count) {
    (void)context;
    return HAL_UART_Transmit_IT(&huart2, (uint8_t *)data, (uint16_t)count) == HAL_OK;
}
static void tx_schedule(void) { tx_stream_kick(&tx_stream, uart_begin, NULL); }

bool board_tx_write(const uint8_t *bytes, size_t length) {
    uint32_t mask = __get_PRIMASK();
    __disable_irq();
    bool accepted = tx_stream_append(&tx_stream, bytes, length);
    if (accepted) tx_schedule();
    if (!mask) __enable_irq();
    return accepted;
}
/* Preserve the C library's legacy character hook, while application records
 * use board_tx_write as one indivisible admission. */
int board_put_char(int value) {
    uint8_t byte = (uint8_t)value;
    return board_tx_write(&byte, 1) ? value : -1;
}
void board_tx_service(void) {
    uint32_t mask = __get_PRIMASK();
    __disable_irq(); tx_schedule();
    if (!mask) __enable_irq();
}
uint32_t board_tx_errors(void) { return tx_stream.start_errors; }
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *uart) {
    if (uart != &huart2) return;
    tx_stream_complete(&tx_stream);
    tx_schedule();
}
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *uart) {
    if (uart != &huart2) return;
    uint16_t next = (uint16_t)((rx_head + 1u) & 255u);
    if (next == rx_tail) { rx_overflow = true; ++rx_losses; }
    else { rx_ring[rx_head] = rx_byte; rx_times[rx_head] = board_micros(); rx_head = next; }
    (void)HAL_UART_Receive_IT(&huart2, &rx_byte, 1);
}
void HAL_UART_ErrorCallback(UART_HandleTypeDef *uart) {
    if (uart == &huart2) { rx_overflow = true; ++rx_losses; (void)HAL_UART_Receive_IT(&huart2, &rx_byte, 1); }
}
int board_get_char(void) {
    if (rx_head == rx_tail) return -1;
    uint8_t value = rx_ring[rx_tail];
    last_rx_time = rx_times[rx_tail];
    rx_tail = (uint16_t)((rx_tail + 1u) & 255u);
    return value;
}
bool board_rx_overflow(void) {
    uint32_t mask = __get_PRIMASK();
    __disable_irq(); bool value = rx_overflow; rx_overflow = false;
    if (!mask) __enable_irq();
    return value;
}
bool board_button(void) { return HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_1) == GPIO_PIN_SET; }
uint32_t board_millis(void) { return HAL_GetTick(); }
unsigned board_tx_space(void) {
    uint32_t mask = __get_PRIMASK();
    __disable_irq();
    unsigned available = (unsigned)tx_stream_space(&tx_stream);
    if (!mask) __enable_irq();
    return available;
}
void board_imu_marker(bool on) {
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_0, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}
void board_led(bool on) { HAL_GPIO_WritePin(GPIOA, GPIO_PIN_5, on ? GPIO_PIN_SET : GPIO_PIN_RESET); }
bool board_read_pot(uint16_t *value) {
    if (!adc_ready) adc_ready = initialize_adc();
    if (!adc_ready) return false;
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_SET);
    bool ok = HAL_ADC_Start(&adc) == HAL_OK && HAL_ADC_PollForConversion(&adc, 2) == HAL_OK;
    if (ok) *value = (uint16_t)HAL_ADC_GetValue(&adc);
    if (HAL_ADC_Stop(&adc) != HAL_OK) ok = false;
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_RESET);
    if (!ok) { (void)HAL_ADC_DeInit(&adc); adc_ready = false; }
    return ok;
}
void HAL_ADC_MspInit(ADC_HandleTypeDef *handle) {
    if (handle->Instance == ADC1) __HAL_RCC_ADC_CLK_ENABLE();
}
void board_init(void) {
    GPIO_InitTypeDef gpio = {0};
    __HAL_RCC_GPIOA_CLK_ENABLE(); __HAL_RCC_GPIOB_CLK_ENABLE();
    gpio.Pin = GPIO_PIN_1; gpio.Mode = GPIO_MODE_INPUT; gpio.Pull = GPIO_PULLDOWN; HAL_GPIO_Init(GPIOA, &gpio);
    gpio.Pin = GPIO_PIN_4; gpio.Mode = GPIO_MODE_OUTPUT_PP; gpio.Pull = GPIO_NOPULL; HAL_GPIO_Init(GPIOA, &gpio);
    gpio.Pin = GPIO_PIN_0; HAL_GPIO_Init(GPIOB, &gpio);
    gpio.Pin = GPIO_PIN_0; gpio.Mode = GPIO_MODE_ANALOG; HAL_GPIO_Init(GPIOA, &gpio);
    adc_ready = initialize_adc();
    board_lab3_init();
    HAL_NVIC_SetPriority(USART2_IRQn, 2, 0); HAL_NVIC_EnableIRQ(USART2_IRQn);
    (void)HAL_UART_Receive_IT(&huart2, &rx_byte, 1);
}
uint32_t board_rx_time(void) { return last_rx_time; }
uint32_t board_rx_losses(void) { return rx_losses; }
static bool initialize_adc(void) {
    adc = (ADC_HandleTypeDef){0};
    adc.Instance = ADC1;
    adc.Init.ClockPrescaler = ADC_CLOCK_SYNC_PCLK_DIV2;
    adc.Init.Resolution = ADC_RESOLUTION_12B; adc.Init.DataAlign = ADC_DATAALIGN_RIGHT;
    adc.Init.ScanConvMode = ADC_SCAN_SEQ_FIXED; adc.Init.EOCSelection = ADC_EOC_SINGLE_CONV;
    adc.Init.NbrOfConversion = 1; adc.Init.ExternalTrigConv = ADC_SOFTWARE_START;
    adc.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_NONE;
    adc.Init.Overrun = ADC_OVR_DATA_OVERWRITTEN;
    adc.Init.SamplingTimeCommon1 = ADC_SAMPLETIME_160CYCLES_5;
    adc.Init.SamplingTimeCommon2 = ADC_SAMPLETIME_160CYCLES_5;
    adc.Init.TriggerFrequencyMode = ADC_TRIGGER_FREQ_LOW;
    adc_ready = HAL_ADC_Init(&adc) == HAL_OK;
    ADC_ChannelConfTypeDef channel = {0};
    channel.Channel = ADC_CHANNEL_0; channel.Rank = ADC_RANK_CHANNEL_NUMBER;
    channel.SamplingTime = ADC_SAMPLINGTIME_COMMON_1;
    if (adc_ready) adc_ready = HAL_ADC_ConfigChannel(&adc, &channel) == HAL_OK;
    if (adc_ready) adc_ready = HAL_ADCEx_Calibration_Start(&adc) == HAL_OK;
    return adc_ready;
}
