#include "difficulty.h"
#include "game.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

int main(void) {
    DifficultyInput input = {0};
    int32_t tolerance = -1;
    assert(!difficulty_for_start(&input, 0, &tolerance));
    difficulty_observe(&input, true, 0, 1000);
    assert(difficulty_for_start(&input, 1100, &tolerance) && tolerance == 2000);
    assert(!difficulty_for_start(&input, 1101, &tolerance));
    difficulty_observe(&input, true, 4095, 1101);
    assert(difficulty_for_start(&input, 1101, &tolerance) && tolerance == 10000);
    Game game; game_init(&game); game.state = GAME_READY; game.calibrated = true;
    game.sample_seen = game.sample_valid = true; game.sample_at = 1101;
    assert(game_start(&game, 1101, tolerance));
    difficulty_observe(&input, true, 0, 1110);
    assert(game.tolerance_mdeg == 10000);
    assert(difficulty_for_start(&input, 1110, &tolerance) && tolerance == 2000);
    difficulty_observe(&input, false, 3000, 1120);
    assert(!input.valid && input.raw == 0 && !difficulty_for_start(&input, 1120, &tolerance));
    difficulty_observe(&input, true, 4096, 1130);
    assert(!input.valid && input.raw == 0);
    difficulty_observe(&input, true, 2048, UINT32_MAX - 50u);
    assert(difficulty_for_start(&input, 49u, &tolerance) && tolerance == 6000);
    assert(!difficulty_for_start(&input, 50u, &tolerance));
    assert(!difficulty_for_start(&input, 49u, NULL));
    puts("difficulty: range, sample age, failure, rollover and game snapshot PASS");
}
