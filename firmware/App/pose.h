#ifndef BALANCE_POSE_H
#define BALANCE_POSE_H
#include <stdbool.h>
#include <stdint.h>
typedef struct {
    int64_t sum;
    int32_t minimum, maximum, baseline;
    uint32_t last_at;
    unsigned count;
    bool failed;
} PoseCalibration;
bool pose_roll(const int32_t accel_mg[3], int32_t *roll_mdeg);
void pose_calibration_begin(PoseCalibration *);
/* Returns true once either 50 points are accepted or the series is rejected. */
bool pose_calibration_feed(PoseCalibration *, uint32_t now, int32_t roll, bool valid);
int32_t pose_tolerance(uint16_t adc);
#endif
