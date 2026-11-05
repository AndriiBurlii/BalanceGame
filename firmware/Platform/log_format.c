#include "log_format.h"
#include <stdint.h>
static void put(char *out, size_t cap, size_t *at, char c) {
    if (*at + 1 < cap) out[*at] = c;
    ++*at;
}
int log_format(char *out, size_t cap, const char *f, va_list args) {
    size_t n = 0;
    while (*f) {
        if (*f != '%') { put(out, cap, &n, *f++); continue; }
        ++f;
        unsigned width = 0;
        while (*f >= '0' && *f <= '9') { width = width * 10u + (unsigned)(*f++ - '0'); if (width > 32) return -1; }
        int wide = *f == 'l'; if (wide) ++f;
        char spec = *f++; uint32_t value;
        if (spec == 's') {
            const char *s = va_arg(args, const char *);
            if (!s) s = "(null)";
            while (*s) put(out, cap, &n, *s++);
            continue;
        }
        if (spec == 'd') {
            int32_t signed_value = wide ? (int32_t)va_arg(args, long) : (int32_t)va_arg(args, int);
            value = (uint32_t)signed_value;
            if (signed_value < 0) { put(out, cap, &n, '-'); value = 0u - value; }
        } else if (spec == 'u' || spec == 'x') {
            value = wide ? (uint32_t)va_arg(args, unsigned long) : va_arg(args, unsigned);
        } else return -1;
        unsigned base = spec == 'x' ? 16u : 10u, count = 0;
        char digits[32];
        do { digits[count++] = "0123456789abcdef"[value % base]; value /= base; } while (value);
        while (count < width) digits[count++] = '0';
        while (count) put(out, cap, &n, digits[--count]);
    }
    if (cap) out[n < cap ? n : cap - 1] = 0;
    return (int)n;
}
