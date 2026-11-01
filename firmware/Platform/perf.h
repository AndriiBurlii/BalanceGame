#ifndef BALANCE_PERF_H
#define BALANCE_PERF_H
#include <stdint.h>
#include <stdbool.h>
typedef enum { PERF_ADC, PERF_IMU, PERF_BUTTON, PERF_COMMAND, PERF_GAME,
               PERF_STORE, PERF_EXPORT, PERF_STATUS, PERF_RETRY, PERF_LOOP, PERF_COUNT } PerfId;
typedef struct {
    uint32_t count, min, max, last, missed, late_max, deadline_misses;
    uint64_t sum;
    int32_t jitter_min, jitter_max;
    bool seen;
} PerfStat;
extern PerfStat perf_stats[PERF_COUNT];
extern uint64_t perf_busy_us;
extern uint32_t perf_started_us;
void perf_reset(uint32_t now);
void perf_record(PerfId, uint32_t start, uint32_t end);
void perf_release(PerfId, uint32_t start, uint32_t period_us, uint32_t late_us);
const char *perf_name(PerfId);
#endif
