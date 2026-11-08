#include "bus_pacing.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
    assert(!bus_settle_elapsed(100, 219, 0, 120));
    assert(bus_settle_elapsed(100, 220, 0, 120));
    assert(!bus_settle_elapsed(65500, 82, 0, 120));
    assert(bus_settle_elapsed(65500, 84, 0, 120));
    assert(!bus_settle_elapsed(100, 101, 1, 120));
    assert(bus_settle_elapsed(100, 101, 2, 120));
    puts("I2C settle: counter wrap and preemption fallback PASS");
}
