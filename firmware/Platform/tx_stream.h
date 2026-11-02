#ifndef BALANCE_TX_STREAM_H
#define BALANCE_TX_STREAM_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Single producer, interrupt-driven consumer. Caller serializes mutations. */
enum { TX_STREAM_CAPACITY = 2048 };
typedef struct {
    uint8_t data[TX_STREAM_CAPACITY];
    volatile uint16_t read_at, write_at;
    volatile uint16_t active;
    volatile uint32_t start_errors;
} TxStream;
size_t tx_stream_space(const TxStream *stream);
bool tx_stream_append(TxStream *stream, const uint8_t *data, size_t length);
size_t tx_stream_peek(const TxStream *stream, const uint8_t **data);
void tx_stream_consume(TxStream *stream, size_t length);
typedef bool (*TxStart)(void *context, const uint8_t *bytes, size_t length);
void tx_stream_kick(TxStream *stream, TxStart start, void *context);
void tx_stream_complete(TxStream *stream);
#endif
