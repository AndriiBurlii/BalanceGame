#include "tx_stream.h"

size_t tx_stream_space(const TxStream *stream) {
    return (stream->read_at + TX_STREAM_CAPACITY - stream->write_at - 1u) % TX_STREAM_CAPACITY;
}
bool tx_stream_append(TxStream *stream, const uint8_t *data, size_t length) {
    if ((!data && length) || length > tx_stream_space(stream)) return false;
    size_t cursor = stream->write_at;
    for (size_t i = 0; i < length; ++i) {
        stream->data[cursor] = data[i];
        if (++cursor == TX_STREAM_CAPACITY) cursor = 0;
    }
    stream->write_at = (uint16_t)cursor; /* publish only the complete record */
    return true;
}
size_t tx_stream_peek(const TxStream *stream, const uint8_t **data) {
    *data = &stream->data[stream->read_at];
    if (stream->read_at <= stream->write_at) return stream->write_at - stream->read_at;
    return TX_STREAM_CAPACITY - stream->read_at;
}
void tx_stream_consume(TxStream *stream, size_t length) {
    const uint8_t *unused;
    size_t available = tx_stream_peek(stream, &unused);
    if (length > available) length = available;
    stream->read_at = (uint16_t)((stream->read_at + length) % TX_STREAM_CAPACITY);
}

void tx_stream_kick(TxStream *stream, TxStart start, void *context) {
    if (stream->active) return;
    const uint8_t *data;
    size_t count = tx_stream_peek(stream, &data);
    if (!count) return;
    stream->active = (uint16_t)count;
    if (!start(context, data, count)) {
        stream->active = 0;
        ++stream->start_errors; /* the record stays queued for the next kick */
    }
}
void tx_stream_complete(TxStream *stream) {
    if (!stream->active) return;
    tx_stream_consume(stream, stream->active);
    stream->active = 0;
}
