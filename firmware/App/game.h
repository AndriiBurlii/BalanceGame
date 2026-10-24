#ifndef BALANCE_GAME_H
#define BALANCE_GAME_H
#include <stdbool.h>
#include <stdint.h>

typedef enum { GAME_UNCALIBRATED, GAME_CALIBRATING, GAME_READY,
               GAME_COUNTDOWN, GAME_ROUND, GAME_RESULT, GAME_FAULT } GameState;
typedef enum { GAME_WON, GAME_LOST, GAME_ABORTED, GAME_INVALID } GameOutcome;
typedef enum { REASON_COMPLETE, REASON_DEADLINE, REASON_USER,
               REASON_BUS, REASON_STALE } GameReason;
typedef struct {
    uint32_t number, duration_ms;
    int32_t tolerance_mdeg;
    uint8_t completed, outcome, reason;
} GameResult;
typedef struct {
    GameState state;
    uint32_t number, started, round_started, hold_started;
    uint32_t sample_at, good_at;
    int32_t baseline_mdeg, roll_mdeg, tolerance_mdeg;
    uint8_t completed;
    bool holding, calibrated, sample_seen, sample_valid, result_pending;
    GameResult result;
} Game;

void game_init(Game *);
bool game_calibrate_begin(Game *);
void game_calibrate_end(Game *, bool ok, int32_t baseline_mdeg);
bool game_start(Game *, uint32_t now, int32_t tolerance_mdeg);
bool game_abort(Game *, uint32_t now);
void game_bus_fault(Game *, uint32_t now);
void game_sample(Game *, uint32_t now, int32_t roll_mdeg, bool valid);
void game_tick(Game *, uint32_t now);
bool game_active(const Game *);
int32_t game_target(const Game *);
uint32_t game_hold_ms(const Game *, uint32_t now);
const char *game_state_name(GameState);
const char *game_outcome_name(GameOutcome);
const char *game_reason_name(GameReason);
#endif
