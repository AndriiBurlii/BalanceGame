#include "board.h"
#include "main.h"
#include "tx_stream.h"
#include <assert.h>
#include <stdio.h>

TestUsart test_usart = {.CR1 = USART_CR1_UE | USART_CR1_RE | USART_CR1_TE};
uint32_t test_primask;
static uint32_t now;

void USART2_IRQHandler(void);
uint32_t board_micros(void) { return now; }

/* Model a snapshot of USART ISR flags and record register writes. */
static void dispatch(uint32_t flags) {
    assert(!test_primask);
    USART2->ICR = 0;
    USART2->TDR = 0x100;
    USART2->ISR = flags;
    USART2_IRQHandler();
}

static void rx(uint8_t byte, uint32_t stamp) {
    now = stamp;
    USART2->RDR = byte;
    dispatch(USART_ISR_RXNE_RXFNE);
}

static void expect_rx(uint8_t byte, uint32_t stamp) {
    assert(board_get_char() == byte);
    assert(board_rx_time() == stamp);
}

static void tx(uint8_t expected) {
    assert(USART2->CR1 & USART_CR1_TXEIE_TXFNFIE);
    dispatch(USART_ISR_TXE_TXFNF);
    assert(USART2->TDR == expected);
}

static void tc(void) {
    assert((USART2->CR1 & (USART_CR1_TXEIE_TXFNFIE | USART_CR1_TCIE)) == USART_CR1_TCIE);
    dispatch(USART_ISR_TC | USART_ISR_TXE_TXFNF);
    assert(USART2->ICR == USART_ICR_TCCF && USART2->TDR == 0x100);
}

int main(void) {
    board_uart_start();
    assert(USART2->CR1 & USART_CR1_RXNEIE_RXFNEIE);
    assert(USART2->CR1 & USART_CR1_PEIE);
    assert(USART2->CR3 & USART_CR3_EIE);
    dispatch(USART_ISR_TC | USART_ISR_TXE_TXFNF);
    assert(USART2->TDR == 0x100 && USART2->ICR == 0);
    assert(board_get_char() == -1 && !board_rx_overflow());

    static const uint8_t response[] = {'O', 'K', '\r', '\n'};
    assert(board_tx_write(response, sizeof(response)));
    now = 100;
    USART2->RDR = 'p';
    dispatch(USART_ISR_RXNE_RXFNE | USART_ISR_TXE_TXFNF);
    assert(USART2->TDR == 0x100);
    expect_rx('p', 100);
    rx('\n', 101);
    expect_rx('\n', 101);
    for (unsigned i = 0; i < sizeof(response); ++i) tx(response[i]);
    dispatch(USART_ISR_TXE_TXFNF);
    assert(USART2->TDR == 0x100 && board_tx_space() == TX_STREAM_CAPACITY - 1 - sizeof(response));
    tc();
    assert(board_tx_space() == TX_STREAM_CAPACITY - 1);
    puts("uart 8N1: asynchronous RX/TX, RX priority, timestamps, TC ownership PASS");

    const uint32_t errors[] = {USART_ISR_FE, USART_ISR_NE, USART_ISR_ORE, USART_ISR_PE,
                              USART_ISR_FE | USART_ISR_NE | USART_ISR_ORE};
    for (unsigned i = 0; i < sizeof(errors)/sizeof(errors[0]); ++i) {
        assert(board_put_char('x') == 'x');
        USART2->RDR = '?';
        now = 200 + i;
        dispatch(USART_ISR_RXNE_RXFNE | USART_ISR_TXE_TXFNF | errors[i]);
        assert(USART2->ICR == errors[i] && USART2->TDR == 0x100);
        assert(board_rx_losses() == i + 1 && board_rx_overflow() && !board_rx_overflow());
        expect_rx('?', 200 + i);
        tx('x');
        tc();
        rx('n', 210 + i);
        expect_rx('n', 210 + i);
    }
    dispatch(USART_ISR_ORE);
    assert(USART2->ICR == USART_ICR_ORECF && board_rx_losses() == 6 && board_rx_overflow());
    assert(board_get_char() == -1);
    puts("uart 8N1: FE/NE/ORE/PE, combined errors, one loss per IRQ, automatic RX continuation PASS");

    for (unsigned i = 0; i < 255; ++i) rx((uint8_t)i, 300 + i);
    dispatch(USART_ISR_RXNE_RXFNE | USART_ISR_ORE);
    assert(board_rx_losses() == 8 && board_rx_overflow());
    for (unsigned i = 0; i < 128; ++i) expect_rx((uint8_t)i, 300 + i);
    for (unsigned i = 0; i < 128; ++i) rx((uint8_t)(255 + i), 555 + i);
    for (unsigned i = 128; i < 383; ++i) expect_rx((uint8_t)i, 300 + i);
    assert(board_get_char() == -1 && !board_rx_overflow());
    puts("uart 8N1: 255-byte RX capacity, overflow diagnostic, wrap, timestamp continuity PASS");

    /* Force the first TX start to fail. The record is retried intact, and
     * crosses the end of the physical buffer because earlier chunks used it. */
    static uint8_t record[TX_STREAM_CAPACITY - 1];
    for (unsigned i = 0; i < sizeof(record); ++i) record[i] = (uint8_t)(i * 29u);
    USART2->CR1 &= ~USART_CR1_TE;
    test_primask = 1;
    assert(board_tx_write(record, sizeof(record)));
    assert(test_primask == 1 && board_tx_errors() == 1 && board_tx_space() == 0);
    assert(!board_tx_write(response, sizeof(response)));
    assert(test_primask == 1);
    test_primask = 0;
    USART2->CR1 |= USART_CR1_TE;
    board_tx_service();
    unsigned spans = 0;
    for (unsigned i = 0; i < sizeof(record); ++i) {
        tx(record[i]);
        if (USART2->CR1 & USART_CR1_TCIE) {
            ++spans;
            tc();
        }
    }
    assert(spans == 2 && board_tx_errors() == 1 && board_tx_space() == TX_STREAM_CAPACITY - 1);
    rx('!', 1000);
    expect_rx('!', 1000);
    puts("uart 8N1: TX backpressure, failed start retry, interrupt mask preservation, contiguous spans and byte-for-byte wrap PASS");
    return 0;
}
