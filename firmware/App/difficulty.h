#ifndef BALANCE_DIFFICULTY_H
#define BALANCE_DIFFICULTY_H
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t sampled_at;
    uint16_t raw;
    bool valid;
} DifficultyInput;

/* Failed or out-of-range conversions invalidate the reading without publishing it. */
void difficulty_observe(DifficultyInput *input, bool conversion_ok, uint16_t raw, uint32_t now);
/* A successful result is a snapshot; subsequent observations do not alter the game. */
bool difficulty_for_start(const DifficultyInput *input, uint32_t now, int32_t *tolerance_mdeg);
#endif
