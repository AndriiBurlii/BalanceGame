#include "history.h"
void history_append(ScoreHistory *h, GameResult result) {
    unsigned position = (h->first + h->count) % HISTORY_CAPACITY;
    if (h->count == HISTORY_CAPACITY) {
        h->first = (h->first + 1) % HISTORY_CAPACITY;
        ++h->overwritten;
    } else ++h->count;
    h->entries[position] = result;
}
void history_snapshot(const ScoreHistory *h, ScoreSnapshot *snapshot) {
    snapshot->count = h->count;
    snapshot->overwritten = h->overwritten;
    for (unsigned i = 0; i < h->count; ++i)
        snapshot->entries[i] = h->entries[(h->first + i) % HISTORY_CAPACITY];
}
