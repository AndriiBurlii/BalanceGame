#ifndef BALANCE_LOG_FORMAT_H
#define BALANCE_LOG_FORMAT_H
#include <stddef.h>
#include <stdarg.h>
/* Fixed internal protocol: strings and 32-bit d/u/x, optional l and zero width.
 * Returns the required length, just like snprintf; unsupported formats fail. */
int log_format(char *, size_t, const char *, va_list);
#endif
