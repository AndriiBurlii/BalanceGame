#ifndef BALANCE_BUS_PACING_H
#define BALANCE_BUS_PACING_H
#include <stdbool.h>
#include <stdint.h>

/* TIM3 counts microseconds modulo 65536. If execution is preempted longer
 * than a full wrap, two SysTick advances conservatively complete this short
 * settle interval even when the 16-bit counter returns near its start. */
static inline bool bus_settle_elapsed(uint16_t start, uint16_t current,
                                      uint32_t elapsed_ms, uint16_t minimum_us) {
    return elapsed_ms >= 2u || (uint16_t)(current - start) >= minimum_us;
}
#endif
