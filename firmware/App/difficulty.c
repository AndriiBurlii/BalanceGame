#include "difficulty.h"
#include "pose.h"

void difficulty_observe(DifficultyInput *input, bool conversion_ok, uint16_t raw, uint32_t now) {
    input->valid = conversion_ok && raw <= 4095u;
    if (input->valid) {
        input->raw = raw;
        input->sampled_at = now;
    }
}

bool difficulty_for_start(const DifficultyInput *input, uint32_t now, int32_t *tolerance_mdeg) {
    if (!input->valid || !tolerance_mdeg || (uint32_t)(now - input->sampled_at) > 100u)
        return false;
    *tolerance_mdeg = pose_tolerance(input->raw);
    return true;
}
