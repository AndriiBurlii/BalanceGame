#include "score_store.h"
#include <string.h>
#define SECTOR 4096u
#define STORE_BYTES (3u * SECTOR)
#define COMMIT 0xc04d17edu

static uint32_t get32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static void put32(uint8_t *p, uint32_t n) {
    for (unsigned i = 0; i < 4; ++i) p[i] = (uint8_t)(n >> (8u * i));
}
uint32_t score_crc(const uint8_t *p, size_t length) {
    uint32_t crc = 0xffffffffu;
    for (size_t i = 0; i < length; ++i) {
        crc ^= p[i];
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ ((0u - (crc & 1u)) & 0xedb88320u);
    }
    return ~crc;
}
void score_encode(uint8_t r[32], const GameResult *g) {
    memset(r, 0xff, 32);
    memcpy(r, "BGS3", 4); r[4] = 1; r[5] = g->outcome; r[6] = g->completed; r[7] = g->reason;
    put32(r + 8, g->number); put32(r + 12, g->duration_ms);
    put32(r + 16, (uint32_t)g->tolerance_mdeg); put32(r + 20, 0);
    put32(r + 24, score_crc(r, 24));
}
bool score_decode(const uint8_t r[32], GameResult *g) {
    if (memcmp(r, "BGS3", 4) || r[4] != 1 || get32(r + 28) != COMMIT ||
        get32(r + 24) != score_crc(r, 24) || r[5] > GAME_INVALID || r[6] > 3 ||
        r[7] > REASON_STALE || get32(r + 16) < 2000 || get32(r + 16) > 10000 ||
        (r[5] == GAME_WON && (r[6] != 3 || r[7] != REASON_COMPLETE))) return false;
    *g = (GameResult){.number = get32(r + 8), .duration_ms = get32(r + 12),
        .tolerance_mdeg = (int32_t)get32(r + 16), .outcome = r[5], .completed = r[6], .reason = r[7]};
    return true;
}
static bool erased(const uint8_t *p) {
    for (unsigned i = 0; i < 32; ++i) if (p[i] != 0xff) return false;
    return true;
}
static bool newer(uint32_t a, uint32_t b) { return (int32_t)(a - b) > 0; }
static void recover(ScoreHistory *h, GameResult g) {
    /* Boot visits physical slots, which can straddle the rotating sector boundary. */
    unsigned pos = 0;
    while (pos < h->count && newer(g.number, h->entries[pos].number)) ++pos;
    if (pos < h->count && h->entries[pos].number == g.number) return;
    if (h->count == HISTORY_CAPACITY) {
        if (!pos) return;
        memmove(h->entries, h->entries + 1, (h->count - 1u) * sizeof(g));
        --pos;
    } else ++h->count;
    for (unsigned i = h->count - 1; i > pos; --i) h->entries[i] = h->entries[i - 1];
    h->entries[pos] = g;
}
static bool fail(ScoreStore *s) {
    ++s->failures; s->available = false; s->phase = SCORE_FAILED; return true;
}
bool score_store_scan_begin(ScoreStore *s, ScoreMedia media, ScoreHistory *h, ScoreStoreScan *scan) {
    memset(s, 0, sizeof(*s)); s->media = media;
    memset(h, 0, sizeof(*h));
    *scan = (ScoreStoreScan){0};
    uint8_t status;
    if (!media.read || !media.program || !media.erase || !media.status ||
        !media.status(media.context, &status) || (status & 1u)) {
        fail(s);
        return false;
    }
    return true;
}
bool score_store_scan_step(ScoreStore *s, ScoreHistory *h, ScoreStoreScan *scan) {
    uint8_t record[32];
    if (scan->checking_tail) {
        /* A torn slot is consumed, never programmed for a second time. */
        if (s->cursor % SECTOR) {
            if (!s->media.read(s->media.context, s->cursor, record, sizeof(record))) {
                fail(s);
                return false;
            }
            if (!erased(record)) {
                s->cursor = (s->cursor + 32) % STORE_BYTES;
                return true;
            }
        }
        s->available = true;
        return false;
    }
    uint32_t address = scan->address;
    if (!s->media.read(s->media.context, address, record, sizeof(record))) {
        fail(s);
        return false;
    }
    GameResult result;
    if (score_decode(record, &result)) {
        recover(h, result);
        ++s->durable;
        if (!scan->found || newer(result.number, s->last_number)) {
            scan->found = true;
            s->last_number = result.number;
            s->cursor = (address + 32) % STORE_BYTES;
        }
    } else if (!erased(record)) {
        ++s->rejected;
    }
    scan->address += 32;
    scan->checking_tail = scan->address == STORE_BYTES;
    return true;
}
bool score_store_open(ScoreStore *s, ScoreMedia media, ScoreHistory *h) {
    ScoreStoreScan scan;
    if (score_store_scan_begin(s, media, h, &scan)) {
        while (score_store_scan_step(s, h, &scan)) {}
    }
    return s->available;
}
bool score_store_submit(ScoreStore *s, const GameResult *g) {
    if (!s->available || s->queued == 4) { ++s->queue_lost; return false; }
    s->queue[(s->head + s->queued) % 4] = *g; ++s->queued;
    return true;
}
bool score_store_step(ScoreStore *s, uint32_t now) {
    if (!s->available || !s->queued) return false;
    if (s->phase != SCORE_IDLE) {
        uint8_t status;
        if (!s->media.status(s->media.context, &status)) return fail(s);
        if (status & 1u) {
            if (now - s->operation_at > 500u) return fail(s);
            return true;
        }
        if (s->phase == SCORE_COMMIT) {
            uint8_t r[32]; GameResult g;
            if (!s->media.read(s->media.context, s->cursor, r, sizeof(r)) ||
                !score_decode(r, &g) || g.number != s->queue[s->head].number) return fail(s);
            ++s->durable; s->last_number = g.number;
            s->cursor = (s->cursor + 32) % STORE_BYTES;
            s->head = (s->head + 1) % 4; --s->queued; s->phase = SCORE_IDLE;
            return true;
        }
        if (s->phase == SCORE_BODY) {
            uint8_t r[28];
            if (!s->media.read(s->media.context, s->cursor, r, sizeof(r)) ||
                memcmp(r, s->record, sizeof(r))) return fail(s);
            uint8_t marker[4]; put32(marker, COMMIT);
            if (!s->media.program(s->media.context, s->cursor + 28, marker, 4)) return fail(s);
            s->phase = SCORE_COMMIT; s->operation_at = now; return true;
        }
        /* Erase has completed; write the body on this visit. */
    } else if (s->cursor % SECTOR == 0) {
        if (!s->media.erase(s->media.context, s->cursor)) return fail(s);
        s->phase = SCORE_ERASING; s->operation_at = now; return true;
    }
    score_encode(s->record, &s->queue[s->head]);
    if (!s->media.program(s->media.context, s->cursor, s->record, 28)) return fail(s);
    s->phase = SCORE_BODY; s->operation_at = now;
    return true;
}
