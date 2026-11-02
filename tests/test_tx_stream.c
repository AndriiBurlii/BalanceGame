#include "tx_stream.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct { unsigned calls; bool fail; size_t length; uint8_t sent[32]; } Sink;
static bool start(void *context, const uint8_t *data, size_t count) {
    Sink *sink = context; ++sink->calls;
    if (sink->fail) return false;
    assert(count <= sizeof(sink->sent));
    memcpy(sink->sent, data, count); sink->length = count; return true;
}
int main(void) {
    TxStream q = {0};
    uint8_t input[TX_STREAM_CAPACITY];
    for (size_t i = 0; i < sizeof(input); ++i) input[i] = (uint8_t)i;
    assert(tx_stream_space(&q) == TX_STREAM_CAPACITY - 1);
    assert(tx_stream_append(&q, input, TX_STREAM_CAPACITY - 8));
    const uint8_t *p;
    assert(tx_stream_peek(&q, &p) == TX_STREAM_CAPACITY - 8);
    assert(!memcmp(p, input, TX_STREAM_CAPACITY - 8));
    assert(!tx_stream_append(&q, input, 8)); /* no partial record on rejection */
    assert(tx_stream_peek(&q, &p) == TX_STREAM_CAPACITY - 8);
    tx_stream_consume(&q, TX_STREAM_CAPACITY - 12);
    assert(tx_stream_append(&q, input, 16)); /* wraps through the end */
    assert(tx_stream_peek(&q, &p) == 12);
    assert(!memcmp(p, input + TX_STREAM_CAPACITY - 12, 4));
    assert(!memcmp(p + 4, input, 8));
    tx_stream_consume(&q, 12);
    assert(tx_stream_peek(&q, &p) == 8 && !memcmp(p, input + 8, 8));
    tx_stream_consume(&q, 8);
    assert(tx_stream_peek(&q, &p) == 0);
    assert(tx_stream_space(&q) == TX_STREAM_CAPACITY - 1);
    assert(!tx_stream_append(&q, NULL, 1));
    Sink sink = {.fail = true};
    assert(tx_stream_append(&q, (const uint8_t *)"FAULT\r\n", 7));
    tx_stream_kick(&q, start, &sink);
    assert(q.start_errors == 1 && q.active == 0);
    assert(tx_stream_peek(&q, &p) == 7 && !memcmp(p, "FAULT\r\n", 7));
    sink.fail = false; tx_stream_kick(&q, start, &sink);
    assert(sink.length == 7 && !memcmp(sink.sent, "FAULT\r\n", 7));
    tx_stream_kick(&q, start, &sink); assert(sink.calls == 2);
    tx_stream_complete(&q); assert(tx_stream_peek(&q, &p) == 0);
    tx_stream_complete(&q); /* duplicate completion cannot consume another record */
    puts("tx stream: whole records, full queue, wrap and contiguous completion PASS");
}
