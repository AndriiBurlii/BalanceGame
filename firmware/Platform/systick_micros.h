#ifndef BALANCE_SYSTICK_MICROS_H
#define BALANCE_SYSTICK_MICROS_H
#include <stdint.h>

/* The down-counter and the HAL tick describe the same millisecond clock.
 * pending indicates that a wrap has occurred but the tick ISR has not yet
 * advanced HAL's count. Caller serializes sampling with interrupts masked. */
static inline uint32_t systick_micros_sample(uint32_t ms, uint32_t reload,
                                             uint32_t value, int pending) {
    return (ms + (pending != 0)) * 1000u +
           (reload - value) * 1000u / (reload + 1u);
}

/* A higher-priority IRQ can interrupt SysTick after exception entry but
 * before HAL_IncTick. Never turn this sub-ms backward sample into a huge
 * unsigned execution time; keep the previous reading until time catches up.
 * Signed comparisons are valid when calls are less than 2^31 us apart. */
static inline uint32_t systick_micros_monotonic(uint32_t *last, uint32_t value) {
    if ((int32_t)(value - *last) < 0) return *last;
    *last = value;
    return value;
}
#endif
