#include "game.h"
#include <string.h>

static const int32_t targets[] = {0, 15000, -15000};
bool game_active(const Game *g) {
    return g->state == GAME_COUNTDOWN || g->state == GAME_ROUND;
}
void game_init(Game *g) { memset(g, 0, sizeof(*g)); }
int32_t game_target(const Game *g) {
    return targets[g->completed < 3 ? g->completed : 2];
}
static void finish(Game *g, uint32_t now, GameOutcome outcome, GameReason reason) {
    g->holding = false;
    g->result = (GameResult){g->number, now - g->started, g->tolerance_mdeg,
                            g->completed, (uint8_t)outcome, (uint8_t)reason};
    g->result_pending = true;
    g->state = outcome == GAME_INVALID ? GAME_FAULT : GAME_RESULT;
    if (outcome == GAME_INVALID) g->calibrated = false;
}
bool game_calibrate_begin(Game *g) {
    if (game_active(g) || g->state == GAME_CALIBRATING) return false;
    g->calibrated = false;
    g->holding = false;
    g->state = GAME_CALIBRATING;
    return true;
}
void game_calibrate_end(Game *g, bool ok, int32_t baseline_mdeg) {
    if (g->state != GAME_CALIBRATING) return;
    g->calibrated = ok;
    if (ok) g->baseline_mdeg = baseline_mdeg;
    g->state = ok ? GAME_READY : GAME_UNCALIBRATED;
}
bool game_start(Game *g, uint32_t now, int32_t tolerance_mdeg) {
    if ((g->state != GAME_READY && g->state != GAME_RESULT) || g->result_pending || !g->calibrated ||
        !g->sample_valid || !g->sample_seen || now - g->sample_at > 40 ||
        tolerance_mdeg < 2000 || tolerance_mdeg > 10000) return false;
    ++g->number;
    g->completed = 0;
    g->holding = false;
    g->started = now;
    g->good_at = now;
    g->tolerance_mdeg = tolerance_mdeg;
    g->state = GAME_COUNTDOWN;
    return true;
}
bool game_abort(Game *g, uint32_t now) {
    if (!game_active(g)) return false;
    finish(g, now, GAME_ABORTED, REASON_USER);
    return true;
}
void game_bus_fault(Game *g, uint32_t now) {
    if (game_active(g)) finish(g, now, GAME_INVALID, REASON_BUS);
    else { g->calibrated = false; g->state = GAME_FAULT; }
    g->sample_valid = false;
    g->holding = false;
}
static bool expire_data(Game *g, uint32_t now) {
    if (g->sample_seen && (game_active(g) || g->calibrated) && now - g->good_at > 100) {
        if (game_active(g)) finish(g, now, GAME_INVALID, REASON_STALE);
        else { g->calibrated = false; g->state = GAME_FAULT; g->holding = false; }
        return true;
    }
    return false;
}
static void open_round(Game *g, uint32_t scheduled) {
    g->state = GAME_ROUND;
    g->round_started = scheduled;
    g->holding = false;
}
void game_sample(Game *g, uint32_t now, int32_t roll_mdeg, bool valid) {
    /* A repeated or backward timestamp cannot create evidence of elapsed hold. */
    if (g->sample_seen &&
        (now == g->sample_at || now - g->sample_at >= UINT32_C(0x80000000))) return;
    uint32_t gap = now - g->sample_at;
    (void)expire_data(g, now);
    if (g->sample_seen && gap > 40) g->holding = false;
    g->sample_at = now;
    g->sample_seen = true;
    g->sample_valid = valid;
    g->roll_mdeg = roll_mdeg;
    if (valid) g->good_at = now;
    else g->holding = false;
    if (g->state == GAME_COUNTDOWN && now - g->started >= 2000)
        open_round(g, g->started + 2000);
    if (g->state != GAME_ROUND) return;
    uint32_t elapsed = now - g->round_started;
    if (elapsed > 20000) {
        finish(g, now, GAME_LOST, REASON_DEADLINE);
        return;
    }
    int64_t error = (int64_t)roll_mdeg - g->baseline_mdeg - game_target(g);
    bool within = valid && error >= -g->tolerance_mdeg && error <= g->tolerance_mdeg;
    if (!within) g->holding = false;
    else if (!g->holding) { g->holding = true; g->hold_started = now; }
    else if (now - g->hold_started >= 3000) {
        ++g->completed;
        if (g->completed == 3) finish(g, now, GAME_WON, REASON_COMPLETE);
        else open_round(g, now);
        return;
    }
    /* A valid completing sample at exactly the deadline took priority above. */
    if (elapsed == 20000) finish(g, now, GAME_LOST, REASON_DEADLINE);
}
void game_tick(Game *g, uint32_t now) {
    if (expire_data(g, now)) return;
    if (g->sample_seen && now - g->sample_at > 40) g->holding = false;
    if (g->state == GAME_COUNTDOWN && now - g->started >= 2000)
        open_round(g, g->started + 2000);
    /* At equality leave the sample handler its chance to complete. */
    if (g->state == GAME_ROUND && now - g->round_started > 20000)
        finish(g, now, GAME_LOST, REASON_DEADLINE);
}
uint32_t game_hold_ms(const Game *g, uint32_t now) {
    return g->holding ? now - g->hold_started : 0;
}
const char *game_state_name(GameState state) {
    const char *names[] = {"uncalibrated","calibrating","ready","countdown","round","result","fault"};
    return state <= GAME_FAULT ? names[state] : "unknown";
}
const char *game_outcome_name(GameOutcome outcome) {
    const char *names[] = {"won","lost","aborted","invalid"};
    return outcome <= GAME_INVALID ? names[outcome] : "unknown";
}
const char *game_reason_name(GameReason reason) {
    const char *names[] = {"complete","deadline","user","bus","stale"};
    return reason <= REASON_STALE ? names[reason] : "unknown";
}
