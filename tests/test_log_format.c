#include "log_format.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
static void compare(size_t capacity, const char *format, ...) {
    char expected[256], actual[256]; memset(actual, 0x55, sizeof(actual));
    va_list a, b; va_start(a, format); va_copy(b, a);
    int e = vsnprintf(expected, capacity, format, a), v = log_format(actual, capacity, format, b);
    va_end(a); va_end(b); assert(e == v);
    if (capacity) assert(!strcmp(expected, actual));
    assert((unsigned char)actual[capacity] == 0x55);
}
int main(void) {
    for (size_t cap = 0; cap < 180; ++cap) {
        compare(cap, "n=%lu d=%ld min=%ld x=%08lx s=%s u=%u p=%02x", 4294967295ul,
                -2147483647l - 1, 0l, 0xabcdef01ul, "snapshot", 0u, 0xffu);
        compare(cap, "TASK name=%s runtime_us=%lu hwm_words=%u priority=%u state=%u total_us=%lu",
                "journal_tx", 3600000000ul, 128u, 1u, 2u, 3601000000ul);
    }
    for (unsigned i = 0; i < 10000; ++i)
        compare(255, "v=%lu signed=%ld hex=%06lx", (unsigned long)(i * 1234567u),
                (long)(int32_t)(i * 7654321u), (unsigned long)i);
    puts("log formatter: protocol values, integer limits, widths and every truncation capacity PASS");
}
