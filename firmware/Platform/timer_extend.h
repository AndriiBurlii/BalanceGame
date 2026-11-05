#ifndef TIMER_EXTEND_H
#define TIMER_EXTEND_H
#include <stdint.h>

/* TIM3 is sampled frequently in the loop and IRQs. Reconstruct elapsed
 * counter ticks modulo 65536. SysTick is only an aid after long gaps; its
 * error over any one gap must be less than half a TIM3 period. */
typedef struct { uint32_t us, ms; uint16_t count; } TimerExtend;
static inline uint32_t timer_extend_sample(TimerExtend *state, uint32_t ms, uint16_t count) {
    uint32_t delta = (uint16_t)(count - state->count);
    uint32_t coarse = (ms - state->ms) * 1000u;
    int32_t difference = (int32_t)(coarse - delta);
    /* Reject a counter sample inconsistent with the coarse clock by more
     * than half a period. In Wokwi TIM3 has occasionally read backwards;
     * accepting that as a wrap adds almost 65536 us. Keep the previous
     * sample so that a following coherent read can recover the interval. */
    if (difference < -32768) return state->us;
    if (difference > 32768)
        delta += ((uint32_t)(difference + 32768) / 65536u) * 65536u;
    state->us += delta;
    state->ms = ms;
    state->count = count;
    return state->us;
}
#endif
