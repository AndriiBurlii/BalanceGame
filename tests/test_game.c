#include "game.h"
#include "history.h"
#include "button.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static Game ready(uint32_t now) {
    Game g;
    game_init(&g);
    assert(!game_start(&g, now, 6000));
    assert(!game_abort(&g, now));
    assert(game_calibrate_begin(&g));
    assert(!game_calibrate_begin(&g));
    game_calibrate_end(&g, true, 0);
    game_sample(&g, now, 0, true);
    return g;
}
static void feed(Game *g, uint32_t first, uint32_t last, int32_t roll) {
    for (uint32_t elapsed = 0; elapsed <= last - first; elapsed += 20)
        game_sample(g, first + elapsed, roll, true);
}
static Game round_one(uint32_t base) {
    Game g = ready(base);
    assert(!game_start(&g, base, 1999));
    assert(!game_start(&g, base, 10001));
    assert(game_start(&g, base, 6000));
    assert(!game_start(&g, base, 6000));
    assert(!game_calibrate_begin(&g));
    feed(&g, base + 20, base + 2000, 14000);
    assert(g.state == GAME_ROUND && !g.holding);
    assert(g.round_started == base + 2000);
    return g;
}
static void three_rounds(void) {
    Game g = round_one(0);
    game_sample(&g, 2020, 0, true);
    assert(g.holding && g.completed == 0);
    feed(&g, 2040, 5000, 0);
    assert(g.completed == 0 && game_hold_ms(&g, 5000) == 2980);
    game_sample(&g, 5020, 0, true);
    assert(g.completed == 1 && g.state == GAME_ROUND && !g.holding);
    assert(game_target(&g) == 15000);
    feed(&g, 5040, 8040, 15000);
    assert(g.completed == 2 && game_target(&g) == -15000);
    feed(&g, 8060, 11060, -15000);
    assert(g.state == GAME_RESULT && g.result.outcome == GAME_WON);
    assert(g.result.completed == 3 && g.result.duration_ms == 11060);
    assert(g.result.reason == REASON_COMPLETE && !g.holding);
    assert(!game_start(&g, 11060, 2000)); /* pending result must be collected */
    g.result_pending = false;
    assert(game_start(&g, 11060, 2000));
    assert(g.number == 2 && g.completed == 0 && g.tolerance_mdeg == 2000);
}
static void interruptions(void) {
    Game g = round_one(0);
    feed(&g, 2020, 5000, 6000); /* inclusive tolerance */
    game_sample(&g, 5020, 6001, true);
    assert(!g.holding);
    feed(&g, 5040, 8020, 0);
    game_sample(&g, 8040, 0, false);
    assert(!g.holding && g.completed == 0);
    game_sample(&g, 8060, 0, true);
    game_sample(&g, 8100, 0, true); /* gap exactly 40 accepted */
    assert(g.hold_started == 8060);
    game_sample(&g, 8141, 0, true);
    assert(g.hold_started == 8141);
    game_sample(&g, 8141, 0, true);
    game_sample(&g, 8140, 0, true);
    assert(g.sample_at == 8141);
    game_tick(&g, 8182);
    assert(!g.holding);
    game_tick(&g, 8241);
    assert(g.state == GAME_ROUND);
    game_tick(&g, 8242);
    assert(g.result.outcome == GAME_INVALID && g.result.reason == REASON_STALE);
    assert(!g.calibrated && !game_start(&g, 8242, 6000));
}
static void deadline(bool late) {
    Game g = round_one(0);
    feed(&g, 2020, 18980, 14000);
    feed(&g, 19000, 21980, 0);
    game_sample(&g, late ? 22020 : 22000, 0, true);
    if (late) assert(g.result.outcome == GAME_LOST && g.completed == 0);
    else assert(g.completed == 1 && g.state == GAME_ROUND);
}
static void invalid_and_abort(void) {
    Game g = ready(0);
    game_tick(&g, 101);
    assert(g.state == GAME_FAULT && !g.calibrated && !g.result_pending);
    g = ready(0);
    game_calibrate_end(&g, true, 3000); /* no effect outside calibration */
    assert(g.baseline_mdeg == 0);
    assert(game_calibrate_begin(&g));
    game_calibrate_end(&g, false, 1000);
    assert(!g.calibrated && g.baseline_mdeg == 0);
    g = ready(0);
    assert(!game_start(&g, 41, 6000));
    assert(game_start(&g, 0, 6000));
    game_bus_fault(&g, 10);
    assert(g.result.outcome == GAME_INVALID && g.result.reason == REASON_BUS);
    g = ready(0);
    assert(game_start(&g, 0, 6000));
    assert(game_abort(&g, 1));
    assert(g.result.outcome == GAME_ABORTED && g.result.duration_ms == 1);
    assert(!game_abort(&g, 2));
    g = round_one(0);
    assert(game_abort(&g, 2001));
    g = round_one(0);
    feed(&g, 2020, 21980, 15000);
    game_tick(&g, 22000);
    assert(g.state == GAME_ROUND);
    game_tick(&g, 22001);
    assert(g.result.outcome == GAME_LOST);
    g = round_one(0);
    game_sample(&g, 2100, 0, false);
    assert(g.state == GAME_ROUND);
    game_sample(&g, 2120, 0, true);
    assert(g.result.outcome == GAME_INVALID); /* new good point cannot hide gap */
    game_init(&g);
    game_bus_fault(&g, 0);
    assert(g.state == GAME_FAULT && !g.result_pending);
}
static void rollover_and_history(void) {
    uint32_t base = UINT32_MAX - 1000;
    Game g = round_one(base);
    feed(&g, base+2020, base+5020, 0);
    assert(g.completed == 1);
    ScoreHistory h = {0}; ScoreSnapshot s;
    for (unsigned i = 1; i <= 40; ++i) {
        GameResult result = {i, i*10, 6000, (uint8_t)(i%4), (uint8_t)(i%4), 0};
        history_append(&h, result);
    }
    history_snapshot(&h, &s);
    assert(h.count == 32 && h.overwritten == 8 && s.entries[0].number == 9);
    assert(s.entries[31].number == 40);
    history_append(&h, (GameResult){41,0,2000,0,GAME_ABORTED,REASON_USER});
    assert(s.overwritten == 8 && s.entries[0].number == 9);
    history_snapshot(&h, &s);
    assert(s.entries[0].number == 10 && s.entries[31].number == 41);
}
static void debounce(void) {
    GameButton b = {0};
    assert(!button_poll(&b, true, 10));
    assert(!button_poll(&b, false, 20));
    assert(!button_poll(&b, true, 25));
    assert(!button_poll(&b, true, 54));
    assert(!button_poll(&b, true, 55));
    assert(button_poll(&b, true, 56));
    assert(!button_poll(&b, true, 500));
    assert(!button_poll(&b, false, 501));
    assert(!button_poll(&b, true, 510));
    assert(!button_poll(&b, false, 520));
    assert(!button_poll(&b, false, 551));
    assert(!button_poll(&b, true, 560));
    assert(!button_poll(&b, true, 590));
    assert(button_poll(&b, true, 591));
}
int main(void) {
    three_rounds(); interruptions(); deadline(false); deadline(true);
    invalid_and_abort(); rollover_and_history(); debounce();
    assert(!strcmp(game_state_name(GAME_READY), "ready"));
    assert(!strcmp(game_state_name(99), "unknown"));
    assert(!strcmp(game_outcome_name(99), "unknown"));
    assert(!strcmp(game_reason_name(99), "unknown"));
    puts("game: rounds, continuous hold, deadlines, faults, history, debounce PASS");
    return 0;
}
