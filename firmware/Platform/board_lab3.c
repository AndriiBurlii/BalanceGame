#include "board.h"
#include "main.h"
#include "systick_micros.h"
#ifdef BALANCE_RTOS
#include "rtos_app.h"
#endif
static volatile uint32_t button_edge;
static uint32_t last_micros;
static uint32_t nor_trace;
void board_lab3_init(void) {
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = GPIO_PIN_1; gpio.Mode = GPIO_MODE_IT_RISING; gpio.Pull = GPIO_PULLDOWN;
    HAL_GPIO_Init(GPIOA, &gpio);
    HAL_NVIC_SetPriority(EXTI0_1_IRQn, 1, 0); HAL_NVIC_EnableIRQ(EXTI0_1_IRQn);
    gpio.Mode = GPIO_MODE_OUTPUT_PP; gpio.Pull = GPIO_NOPULL; gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Pin = GPIO_PIN_1; HAL_GPIO_Init(GPIOB, &gpio);
    gpio.Pin = GPIO_PIN_6 | GPIO_PIN_7 | GPIO_PIN_8 | GPIO_PIN_9; HAL_GPIO_Init(GPIOA, &gpio);
    board_fixture(false);
    board_flash_power(true); HAL_GPIO_WritePin(GPIOA, GPIO_PIN_8, GPIO_PIN_SET);
    gpio.Pin = GPIO_PIN_3 | GPIO_PIN_4 | GPIO_PIN_5; gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Alternate = GPIO_AF0_SPI1; HAL_GPIO_Init(GPIOB, &gpio);
    __HAL_RCC_SPI1_CLK_ENABLE();
    SPI1->CR1 = SPI_CR1_MSTR | SPI_CR1_SSM | SPI_CR1_SSI | SPI_CR1_BR_2;
    SPI1->CR2 = (7u << SPI_CR2_DS_Pos) | SPI_CR2_FRXTH;
    SPI1->CR1 |= SPI_CR1_SPE;
    __HAL_RCC_TIM3_CLK_ENABLE();
    TIM3->CR1 = 0; TIM3->PSC = SystemCoreClock / 1000000u - 1u;
    TIM3->ARR = 65535; TIM3->EGR = TIM_EGR_UG; TIM3->SR = 0;
    TIM3->DIER = 0;
    TIM3->CR1 = TIM_CR1_CEN;
}
uint32_t board_micros(void) {
    uint32_t mask = __get_PRIMASK(); __disable_irq();
    uint32_t ms = board_millis(), reload = SysTick->LOAD, value = SysTick->VAL;
    int pending = (SCB->ICSR & SCB_ICSR_PENDSTSET_Msk) != 0;
    if (pending) value = SysTick->VAL;
    uint32_t result = systick_micros_monotonic(&last_micros,
        systick_micros_sample(ms, reload, value, pending));
    if (!mask) __enable_irq();
    return result;
}
void EXTI0_1_IRQHandler(void) { HAL_GPIO_EXTI_IRQHandler(GPIO_PIN_1); }
void HAL_GPIO_EXTI_Rising_Callback(uint16_t pin) {
    if (pin == GPIO_PIN_1) {
        button_edge = board_micros();
#ifdef BALANCE_RTOS
        rtos_button_isr();
#endif
    }
}
uint32_t board_button_time(void) { return button_edge; }
void board_probe(unsigned channel, bool on) {
    if (channel == 0) GPIOB->BSRR = 1u << (on ? 1 : 17);
    else GPIOA->BSRR = 1u << (on ? 6 : 22);
}
void board_flash_power(bool on) { HAL_GPIO_WritePin(GPIOA, GPIO_PIN_7, on ? GPIO_PIN_SET : GPIO_PIN_RESET); }
void board_fixture(bool on) { HAL_GPIO_WritePin(GPIOA, GPIO_PIN_9, on ? GPIO_PIN_SET : GPIO_PIN_RESET); }
void board_reboot(void) { NVIC_SystemReset(); }
static bool spi_byte(uint8_t out, uint8_t *in) {
    uint32_t start = board_millis();
    while (!(SPI1->SR & SPI_SR_TXE)) if (board_millis() - start >= 2) return false;
    *(volatile uint8_t *)&SPI1->DR = out;
    while (!(SPI1->SR & SPI_SR_RXNE)) if (board_millis() - start >= 2) return false;
    uint8_t value = *(volatile uint8_t *)&SPI1->DR;
    if (in) *in = value;
    return true;
}
static bool transfer(uint8_t opcode, bool address, uint32_t at,
                     const uint8_t *out, uint8_t *in, size_t length) {
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_8, GPIO_PIN_RESET);
    bool ok = spi_byte(opcode, NULL);
    if (address) for (int shift = 16; shift >= 0 && ok; shift -= 8) ok = spi_byte((uint8_t)(at >> shift), NULL);
    for (size_t i = 0; i < length && ok; ++i) ok = spi_byte(out ? out[i] : 0xff, in ? in + i : NULL);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_8, GPIO_PIN_SET);
    return ok;
}
static bool nor_read(void *ctx, uint32_t address, uint8_t *out, size_t n) {
    (void)ctx; return transfer(0x03, true, address, NULL, out, n);
}
static bool nor_status(void *ctx, uint8_t *status) {
    (void)ctx; return transfer(0x05, false, 0, NULL, status, 1) && *status != 0xff;
}
static bool write_enable(void) {
    uint8_t status = 0xff;
    bool ok = transfer(0x06, false, 0, NULL, NULL, 0) && nor_status(NULL, &status);
    nor_trace = 0x060000u | ((uint32_t)ok << 8) | status;
    return ok && (status & 3u) == 2;
}
static bool nor_program(void *ctx, uint32_t address, const uint8_t *data, size_t n) {
    (void)ctx;
    if (!n || n > 256 || address / 256 != (address + n - 1) / 256 || !write_enable()) return false;
    bool ok = transfer(0x02, true, address, data, NULL, n);
    nor_trace = 0x020000u | ((uint32_t)ok << 8) | (uint32_t)n;
    return ok;
}
uint32_t board_nor_trace(void) { return nor_trace; }
static bool nor_erase(void *ctx, uint32_t address) {
    (void)ctx; return address % 4096 == 0 && write_enable() && transfer(0x20, true, address, NULL, NULL, 0);
}
ScoreMedia board_score_media(void) {
    uint8_t id[3] = {0};
    if (!transfer(0x9f, false, 0, NULL, id, 3) || id[0] != 0xef || id[1] != 0x40 || id[2] != 0x16)
        return (ScoreMedia){0};
    return (ScoreMedia){NULL, nor_read, nor_program, nor_erase, nor_status};
}
extern uint8_t _estack;
extern uint32_t _Min_Stack_Size;
void board_stack_paint(void) {
    uint32_t *p = (uint32_t *)((uintptr_t)&_estack - (uintptr_t)&_Min_Stack_Size);
    uint32_t *limit = (uint32_t *)(uintptr_t)__get_MSP() - 16;
    while (p < limit) *p++ = 0xdeadbeefu;
}
unsigned board_stack_used(void) {
    uint32_t *p = (uint32_t *)((uintptr_t)&_estack - (uintptr_t)&_Min_Stack_Size);
    while ((uintptr_t)p < (uintptr_t)&_estack && *p == 0xdeadbeefu) ++p;
    return (unsigned)((uintptr_t)&_estack - (uintptr_t)p);
}
