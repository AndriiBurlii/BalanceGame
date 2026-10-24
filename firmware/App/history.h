#ifndef BALANCE_HISTORY_H
#define BALANCE_HISTORY_H
#include "game.h"
#define HISTORY_CAPACITY 32
typedef struct {
    GameResult entries[HISTORY_CAPACITY];
    uint32_t overwritten;
    unsigned first, count;
} ScoreHistory;
typedef struct {
    GameResult entries[HISTORY_CAPACITY];
    uint32_t overwritten;
    unsigned count;
} ScoreSnapshot;
void history_append(ScoreHistory *, GameResult);
void history_snapshot(const ScoreHistory *, ScoreSnapshot *);
#endif
