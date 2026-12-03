#ifndef BALANCE_SCORE_STORE_H
#define BALANCE_SCORE_STORE_H
#include "history.h"
#include <stddef.h>

/* One owner in foreground. Each callback transfers one bounded SPI transaction. */
typedef struct {
    void *context;
    bool (*read)(void *, uint32_t, uint8_t *, size_t);
    bool (*program)(void *, uint32_t, const uint8_t *, size_t);
    bool (*erase)(void *, uint32_t);
    bool (*status)(void *, uint8_t *);
} ScoreMedia;
typedef enum { SCORE_IDLE, SCORE_ERASING, SCORE_BODY, SCORE_COMMIT, SCORE_FAILED } ScorePhase;
typedef struct {
    ScoreMedia media;
    ScorePhase phase;
    uint32_t cursor, operation_at, durable, rejected, failures, queue_lost, last_number;
    GameResult queue[4];
    uint8_t record[32], queued, head;
    bool available;
} ScoreStore;
typedef struct {
    uint32_t address;
    bool found, checking_tail;
} ScoreStoreScan;
/* Begin an open, then visit at most one slot per step. False from step is
 * terminal. Inspect store.available to distinguish success from failure. */
bool score_store_scan_begin(ScoreStore *, ScoreMedia, ScoreHistory *, ScoreStoreScan *);
bool score_store_scan_step(ScoreStore *, ScoreHistory *, ScoreStoreScan *);
uint32_t score_crc(const uint8_t *, size_t);
void score_encode(uint8_t record[32], const GameResult *);
bool score_decode(const uint8_t record[32], GameResult *);
bool score_store_open(ScoreStore *, ScoreMedia, ScoreHistory *);
bool score_store_submit(ScoreStore *, const GameResult *);
bool score_store_step(ScoreStore *, uint32_t now_ms);
#endif
