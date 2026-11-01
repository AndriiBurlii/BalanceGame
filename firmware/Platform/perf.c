#include "perf.h"
#include <string.h>
PerfStat perf_stats[PERF_COUNT];
uint64_t perf_busy_us;
uint32_t perf_started_us;
void perf_reset(uint32_t now) {
    memset(perf_stats, 0, sizeof(perf_stats)); perf_busy_us = 0; perf_started_us = now;
}
const char *perf_name(PerfId i) {
    static const char *const names[] = {"adc", "imu", "button", "command", "game", "store", "export", "status", "retry", "loop"};
    return names[i];
}
void perf_record(PerfId i, uint32_t start, uint32_t end) {
    PerfStat *s = &perf_stats[i]; uint32_t elapsed = end - start;
    if (!s->count || elapsed < s->min) s->min = elapsed;
    if (elapsed > s->max) s->max = elapsed;
    ++s->count; s->sum += elapsed;
    if (i != PERF_LOOP) perf_busy_us += elapsed;
}
void perf_release(PerfId i, uint32_t start, uint32_t period, uint32_t late) {
    PerfStat *s = &perf_stats[i];
    if (s->seen) {
        int32_t jitter = (int32_t)(start - s->last) - (int32_t)period;
        if (s->count == 1 || jitter < s->jitter_min) s->jitter_min = jitter;
        if (s->count == 1 || jitter > s->jitter_max) s->jitter_max = jitter;
    }
    s->seen = true; s->last = start;
    s->missed += late / period;
    if (late > s->late_max) s->late_max = late;
    if (late >= period) ++s->deadline_misses;
}
