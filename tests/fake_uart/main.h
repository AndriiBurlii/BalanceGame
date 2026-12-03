#ifndef BALANCE_TEST_UART_REGISTERS_H
#define BALANCE_TEST_UART_REGISTERS_H

#include <stdint.h>

typedef struct {
    volatile uint32_t CR1, CR3, ISR, ICR, RDR, TDR;
} TestUsart;
extern TestUsart test_usart;
extern uint32_t test_primask;
#define USART2 (&test_usart)

#define USART_CR1_UE (1u << 0)
#define USART_CR1_RE (1u << 2)
#define USART_CR1_TE (1u << 3)
#define USART_CR1_RXNEIE_RXFNEIE (1u << 5)
#define USART_CR1_TCIE (1u << 6)
#define USART_CR1_TXEIE_TXFNFIE (1u << 7)
#define USART_CR1_PEIE (1u << 8)
#define USART_CR3_EIE (1u << 0)
#define USART_ISR_PE (1u << 0)
#define USART_ISR_FE (1u << 1)
#define USART_ISR_NE (1u << 2)
#define USART_ISR_ORE (1u << 3)
#define USART_ISR_RXNE_RXFNE (1u << 5)
#define USART_ISR_TC (1u << 6)
#define USART_ISR_TXE_TXFNF (1u << 7)
#define USART_ICR_PECF (1u << 0)
#define USART_ICR_FECF (1u << 1)
#define USART_ICR_NECF (1u << 2)
#define USART_ICR_ORECF (1u << 3)
#define USART_ICR_TCCF (1u << 6)

static inline uint32_t __get_PRIMASK(void) { return test_primask; }
static inline void __disable_irq(void) { test_primask = 1; }
static inline void __enable_irq(void) { test_primask = 0; }
static inline void __DMB(void) {}

#endif
