#include "systick_micros.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
    assert(systick_micros_sample(10, 47999, 47999, 0) == 10000);
    assert(systick_micros_sample(10, 47999, 23999, 0) == 10500);
    assert(systick_micros_sample(10, 47999, 47999, 1) == 11000);
    uint32_t last = 10999;
    assert(systick_micros_monotonic(&last, 10050) == 10999);
    assert(systick_micros_monotonic(&last, 11000) == 11000);
    last = 0xfffffff0u;
    assert(systick_micros_monotonic(&last, 20u) == 20u);
    puts("SysTick: sub-ms, pending tick, backward sample and wrap PASS");
}
