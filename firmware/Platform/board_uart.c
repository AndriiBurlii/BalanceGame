#include "board.h"
#include "main.h"
#include "tx_stream.h"

enum { RX_CAPACITY = 256 };
static volatile uint16_t rx_head, rx_tail;
static volatile bool rx_overflow;
static uint8_t rx_ring[RX_CAPACITY];
static uint32_t rx_times[RX_CAPACITY], last_rx_time;
static volatile uint32_t rx_losses;
static TxStream tx_stream;
static const uint8_t *tx_next;
static uint16_t tx_remaining;

#define TX_INTERRUPTS (USART_CR1_TXEIE_TXFNFIE | USART_CR1_TCIE)
#define RX_ERRORS (USART_ISR_PE | USART_ISR_FE | USART_ISR_NE | USART_ISR_ORE)
_Static_assert(USART_ISR_PE == USART_ICR_PECF && USART_ISR_FE == USART_ICR_FECF &&
               USART_ISR_NE == USART_ICR_NECF && USART_ISR_ORE == USART_ICR_ORECF,
               "USART error flags must match their clear bits");

void board_uart_start(void) {
    /* Cube configures USART2 for 115200, 8N1, RX/TX and no FIFO or DMA. */
    USART2->CR3 |= USART_CR3_EIE;
    USART2->CR1 |= USART_CR1_RXNEIE_RXFNEIE | USART_CR1_PEIE;
}

static void note_rx_loss(void) {
    rx_overflow = true;
    ++rx_losses;
}

static void receive_byte(uint8_t value) {
    uint16_t head = rx_head;
    uint16_t next = (uint16_t)((head + 1u) % RX_CAPACITY);
    if (next == rx_tail) {
        note_rx_loss();
        return;
    }
    rx_ring[head] = value;
    rx_times[head] = board_micros();
    __DMB();
    rx_head = next;
}

/* Called with interrupts masked or from the UART ISR. The record stays in
 * TxStream until the last byte of the active span has left the shifter. */
static bool uart_begin(void *context, const uint8_t *data, size_t count) {
    (void)context;
    uint32_t control = USART2->CR1;
    if ((control & (USART_CR1_UE | USART_CR1_TE)) != (USART_CR1_UE | USART_CR1_TE) ||
        (control & TX_INTERRUPTS)) return false;
    tx_next = data;
    tx_remaining = (uint16_t)count;
    USART2->CR1 = control | USART_CR1_TXEIE_TXFNFIE;
    return true;
}

static void tx_schedule(void) {
    tx_stream_kick(&tx_stream, uart_begin, NULL);
}

void USART2_IRQHandler(void) {
    uint32_t flags = USART2->ISR;
    uint32_t control = USART2->CR1;
    uint32_t errors = flags & RX_ERRORS;
    bool received = (flags & USART_ISR_RXNE_RXFNE) && (control & USART_CR1_RXNEIE_RXFNEIE);
    if (errors) USART2->ICR = errors;
    if (received) receive_byte((uint8_t)USART2->RDR);
    if (errors) note_rx_loss();
    if (received || errors) return;

    if ((flags & USART_ISR_TXE_TXFNF) && (control & USART_CR1_TXEIE_TXFNFIE)) {
        USART2->TDR = *tx_next++;
        if (--tx_remaining == 0)
            USART2->CR1 = (control & ~USART_CR1_TXEIE_TXFNFIE) | USART_CR1_TCIE;
        return;
    }
    if ((flags & USART_ISR_TC) && (control & USART_CR1_TCIE)) {
        USART2->ICR = USART_ICR_TCCF;
        USART2->CR1 = control & ~USART_CR1_TCIE;
        tx_stream_complete(&tx_stream);
        tx_schedule();
    }
}

bool board_tx_write(const uint8_t *bytes, size_t length) {
    uint32_t mask = __get_PRIMASK();
    __disable_irq();
    bool accepted = tx_stream_append(&tx_stream, bytes, length);
    if (accepted) tx_schedule();
    if (!mask) __enable_irq();
    return accepted;
}

int board_put_char(int value) {
    uint8_t byte = (uint8_t)value;
    return board_tx_write(&byte, 1) ? value : -1;
}

void board_tx_service(void) {
    uint32_t mask = __get_PRIMASK();
    __disable_irq();
    tx_schedule();
    if (!mask) __enable_irq();
}

unsigned board_tx_space(void) {
    uint32_t mask = __get_PRIMASK();
    __disable_irq();
    unsigned available = (unsigned)tx_stream_space(&tx_stream);
    if (!mask) __enable_irq();
    return available;
}

uint32_t board_tx_errors(void) {
    return tx_stream.start_errors;
}

int board_get_char(void) {
    uint16_t tail = rx_tail;
    if (tail == rx_head) return -1;
    __DMB();
    uint8_t value = rx_ring[tail];
    last_rx_time = rx_times[tail];
    __DMB();
    rx_tail = (uint16_t)((tail + 1u) % RX_CAPACITY);
    return value;
}

bool board_rx_overflow(void) {
    uint32_t mask = __get_PRIMASK();
    __disable_irq();
    bool overflow = rx_overflow;
    rx_overflow = false;
    if (!mask) __enable_irq();
    return overflow;
}

uint32_t board_rx_time(void) {
    return last_rx_time;
}

uint32_t board_rx_losses(void) {
    return rx_losses;
}
