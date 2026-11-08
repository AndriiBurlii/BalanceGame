#include "timer_extend.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
    TimerExtend t = {100000u, 100u, 57158u};
    /* Actual diagnostic trace: a backward sample must not add a false wrap. */
    assert(timer_extend_sample(&t, 100u, 57131u) == 100000u);
    assert(t.count == 57158u && t.ms == 100u);
    assert(timer_extend_sample(&t, 100u, 57200u) == 100042u);
    /* Normal 16-bit wrap, a longer gap, and 32-bit output wrap. */
    t = (TimerExtend){0u, 0u, 65500u};
    assert(timer_extend_sample(&t, 1u, 964u) == 1000u);
    t = (TimerExtend){0u, 0u, 100u};
    assert(timer_extend_sample(&t, 100u, (uint16_t)(100u + 100000u)) == 100000u);
    t = (TimerExtend){0xfffffff0u, 0xffffffffu, 65500u};
    assert(timer_extend_sample(&t, 0u, 964u) == 984u);
    puts("TIM3 extension: inconsistent sample, wrap and recovery PASS");
}
