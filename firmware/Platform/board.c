#include "board.h"
#include "main.h"
#include "tx_stream.h"
#include "bus_pacing.h"

extern UART_HandleTypeDef huart2;
static volatile uint16_t rx_head, rx_tail;
static volatile bool rx_overflow;
static uint8_t rx_byte, rx_ring[256];
static uint32_t rx_times[256], last_rx_time;
static volatile uint32_t rx_losses;
static TxStream tx_stream;

static uint32_t bus_started;
/* A high-priority, bounded RX ISR prevents UART callbacks from delaying
 * consumption of consecutive I2C bytes. The super-loop owns the transaction;
 * only this buffer and index are shared with the ISR. */
static volatile uint8_t *volatile irq_rx_data;
static volatile size_t irq_rx_count, irq_rx_index;
void I2C1_IRQHandler(void) {
    if (I2C1->ISR & I2C_ISR_RXNE) {
        uint8_t byte = (uint8_t)I2C1->RXDR;
        size_t i = irq_rx_index;
        if (irq_rx_data && i < irq_rx_count) { irq_rx_data[i] = byte; irq_rx_index = i + 1; }
    }
}

/* TIM3 is started by board_lab3_init before any sensor transaction. */
static void delay_us(uint16_t us) {
    uint32_t started_ms = HAL_GetTick();
    uint16_t started_us = (uint16_t)TIM3->CNT;
    while (!bus_settle_elapsed(started_us, (uint16_t)TIM3->CNT,
                               (uint32_t)(HAL_GetTick() - started_ms), us)) {
        /* Preserve the 120-us model settle time and the transaction deadline. */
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
            irq_rx_data = bytes; irq_rx_count = count; irq_rx_index = 0;
            I2C1->CR1 |= I2C_CR1_RXIE;
            I2C1->CR2 = ((uint32_t)address << 1) | ((uint32_t)count << 16) |
                        I2C_CR2_RD_WRN | I2C_CR2_AUTOEND | I2C_CR2_START;
            index = 0; phase = RX_DATA;
            break;
        case RX_DATA:
            if (irq_rx_index == count) phase = RX_STOP;
            else if ((flags & I2C_ISR_STOPF) && !(flags & I2C_ISR_RXNE)) {
                result = BUS_ERROR; phase = BUS_DONE;
            }
            break;
        case RX_STOP:
            if (flags & I2C_ISR_STOPF) { delay_us(120); phase = BUS_DONE; }
            break;
        case BUS_DONE: break;
        }
    }
    I2C1->CR1 &= ~I2C_CR1_RXIE;
    irq_rx_data = NULL;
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

/* Normal periodic sampling advances in bounded steps; it must not hold the
 * foreground while the sensor clocks out its 14-byte response. */
typedef enum { ASYNC_IDLE, ASYNC_REGISTER, ASYNC_STOP, ASYNC_BEGIN_RX,
               ASYNC_RECEIVE, ASYNC_FINAL_STOP, ASYNC_FINISH } AsyncPhase;
static struct {
    AsyncPhase phase;
    uint8_t address, bytes[14];
    uint32_t started_ms, ready_us;
} async_imu;
static const uint32_t i2c_clear = I2C_ICR_STOPCF | I2C_ICR_NACKCF |
    I2C_ICR_BERRCF | I2C_ICR_ARLOCF | I2C_ICR_OVRCF;

void board_imu_cancel(void) {
    if (async_imu.phase == ASYNC_IDLE) return;
    I2C1->CR1 &= ~I2C_CR1_RXIE;
    irq_rx_data = NULL;
    if (I2C1->ISR & I2C_ISR_BUSY) {
        I2C1->CR2 |= I2C_CR2_STOP;
        I2C1->CR1 &= ~I2C_CR1_PE;
        I2C1->CR1 |= I2C_CR1_PE;
    }
    I2C1->ICR = i2c_clear;
    I2C1->CR2 = 0;
    async_imu.phase = ASYNC_IDLE;
}
bool board_imu_begin(uint8_t address) {
    if (async_imu.phase != ASYNC_IDLE || address > 127u) return false;
    async_imu.address = address;
    async_imu.started_ms = HAL_GetTick();
    I2C1->ICR = i2c_clear;
    I2C1->CR2 = ((uint32_t)address << 1) | (1u << 16) |
                I2C_CR2_AUTOEND | I2C_CR2_START;
    async_imu.ready_us = board_micros() + 120u;
    async_imu.phase = ASYNC_REGISTER;
    return true;
}
int board_imu_poll(uint8_t data[14], BusResult *result) {
    if (async_imu.phase == ASYNC_IDLE) { *result = BUS_ERROR; return 1; }
    uint32_t flags = I2C1->ISR;
    BusResult error = BUS_OK;
    if (flags & I2C_ISR_NACKF) error = BUS_NACK;
    else if (flags & (I2C_ISR_BERR | I2C_ISR_ARLO | I2C_ISR_OVR)) error = BUS_ERROR;
    /* RX and STOP can finish in hardware while foreground emits a record.
     * Recognize that completion before checking the foreground deadline. */
    else if ((async_imu.phase == ASYNC_RECEIVE || async_imu.phase == ASYNC_FINAL_STOP) &&
             irq_rx_index == sizeof(async_imu.bytes) && (flags & I2C_ISR_STOPF)) {
        async_imu.ready_us = board_micros() + 120u;
        async_imu.phase = ASYNC_FINISH;
    } else if (async_imu.phase != ASYNC_FINISH &&
               (uint32_t)(HAL_GetTick() - async_imu.started_ms) >= 20u) error = BUS_TIMEOUT;
    if (error != BUS_OK) { board_imu_cancel(); *result = error; return 1; }
    if ((int32_t)(board_micros() - async_imu.ready_us) < 0) return 0;
    switch (async_imu.phase) {
    case ASYNC_REGISTER:
        if (flags & I2C_ISR_TXIS) {
            I2C1->TXDR = 0x3b;
            async_imu.ready_us = board_micros() + 120u;
            async_imu.phase = ASYNC_STOP;
        }
        break;
    case ASYNC_STOP:
        if (flags & I2C_ISR_STOPF) {
            I2C1->ICR = i2c_clear;
            async_imu.ready_us = board_micros() + 120u;
            async_imu.phase = ASYNC_BEGIN_RX;
        }
        break;
    case ASYNC_BEGIN_RX:
        irq_rx_data = async_imu.bytes; irq_rx_count = sizeof(async_imu.bytes); irq_rx_index = 0;
        I2C1->CR1 |= I2C_CR1_RXIE;
        I2C1->CR2 = ((uint32_t)async_imu.address << 1) | (14u << 16) |
                    I2C_CR2_RD_WRN | I2C_CR2_AUTOEND | I2C_CR2_START;
        async_imu.phase = ASYNC_RECEIVE;
        break;
    case ASYNC_RECEIVE:
        if (irq_rx_index == sizeof(async_imu.bytes)) async_imu.phase = ASYNC_FINAL_STOP;
        else if ((flags & I2C_ISR_STOPF) && !(flags & I2C_ISR_RXNE)) {
            board_imu_cancel(); *result = BUS_ERROR; return 1;
        }
        break;
    case ASYNC_FINAL_STOP:
        if (flags & I2C_ISR_STOPF) {
            async_imu.ready_us = board_micros() + 120u;
            async_imu.phase = ASYNC_FINISH;
        }
        break;
    case ASYNC_FINISH:
        for (unsigned i = 0; i < sizeof(async_imu.bytes); ++i) data[i] = async_imu.bytes[i];
        board_imu_cancel(); *result = BUS_OK; return 1;
    case ASYNC_IDLE: break;
    }
    return 0;
}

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
void board_init(void) {
    GPIO_InitTypeDef gpio = {0};
    __HAL_RCC_GPIOA_CLK_ENABLE(); __HAL_RCC_GPIOB_CLK_ENABLE();
    gpio.Pin = GPIO_PIN_1; gpio.Mode = GPIO_MODE_INPUT; gpio.Pull = GPIO_PULLDOWN; HAL_GPIO_Init(GPIOA, &gpio);
    gpio.Pin = GPIO_PIN_4; gpio.Mode = GPIO_MODE_OUTPUT_PP; gpio.Pull = GPIO_NOPULL; HAL_GPIO_Init(GPIOA, &gpio);
    gpio.Pin = GPIO_PIN_0; HAL_GPIO_Init(GPIOB, &gpio);
    gpio.Pin = GPIO_PIN_0; gpio.Mode = GPIO_MODE_ANALOG; HAL_GPIO_Init(GPIOA, &gpio);
    board_lab3_init();
    HAL_NVIC_SetPriority(I2C1_IRQn, 0, 0); HAL_NVIC_EnableIRQ(I2C1_IRQn);
    HAL_NVIC_SetPriority(USART2_IRQn, 2, 0); HAL_NVIC_EnableIRQ(USART2_IRQn);
    (void)HAL_UART_Receive_IT(&huart2, &rx_byte, 1);
}
uint32_t board_rx_time(void) { return last_rx_time; }
uint32_t board_rx_losses(void) { return rx_losses; }
