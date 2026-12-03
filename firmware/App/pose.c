#include "pose.h"
#include <math.h>
#include <string.h>

#if defined(__ARM_ARCH_6M__) && defined(__NEWLIB__) && \
    __NEWLIB__ == 4 && __NEWLIB_MINOR__ == 5 && __NEWLIB_PATCHLEVEL__ == 0
enum { MIN_ACCEL_MG = 850, MAX_ACCEL_MG = 1150 };
bool pose_roll(const int32_t a[3], int32_t *roll) {
    int32_t x = a[0], y = a[1], z = a[2];
    /* Per-axis bounds exclude out-of-range values before squaring. */
    if (x < -MAX_ACCEL_MG || x > MAX_ACCEL_MG ||
        y < -MAX_ACCEL_MG || y > MAX_ACCEL_MG ||
        z <= 0 || z > MAX_ACCEL_MG) return false;
    int32_t abs_y = y < 0 ? -y : y;
    if (abs_y > z) return false;
    int32_t norm2 = x*x + y*y + z*z;
    if (norm2 < MIN_ACCEL_MG*MIN_ACCEL_MG ||
        norm2 > MAX_ACCEL_MG*MAX_ACCEL_MG) return false;

    const float millidegrees_per_radian = 180000.0f / 3.14159265358979323846f;
    /* This newlib's atan2f uses atanf(abs(y/z)) in the accepted wedge.
     * Match its sign and rounding without linking the other quadrants. */
    float degrees = atanf((float)abs_y / (float)z) * millidegrees_per_radian;
    int32_t magnitude = (int32_t)(degrees + 0.5f);
    *roll = y < 0 ? -magnitude : magnitude;
    return true;
}
#else
bool pose_roll(const int32_t a[3], int32_t *roll) {
    float x = (float)a[0], y = (float)a[1], z = (float)a[2];
    float norm2 = x*x + y*y + z*z;
    if (norm2 < 850.0f*850.0f || norm2 > 1150.0f*1150.0f) return false;
    float degrees = atan2f((float)y, (float)z) * (180000.0f / 3.14159265358979323846f);
    if (!isfinite(degrees) || degrees < -45000.0f || degrees > 45000.0f) return false;
    *roll = (int32_t)(degrees + (degrees >= 0 ? 0.5f : -0.5f));
    return true;
}
#endif
void pose_calibration_begin(PoseCalibration *c) { memset(c, 0, sizeof(*c)); }
bool pose_calibration_feed(PoseCalibration *c, uint32_t now, int32_t roll, bool valid) {
    if (c->failed || c->count == 50) return true;
    if (!valid || roll < -10000 || roll > 10000 ||
        (c->count && (now - c->last_at > 40 || now == c->last_at))) {
        c->failed = true;
        return true;
    }
    if (!c->count) c->minimum = c->maximum = roll;
    if (roll < c->minimum) c->minimum = roll;
    if (roll > c->maximum) c->maximum = roll;
    if (c->maximum - c->minimum > 1000) { c->failed = true; return true; }
    c->last_at = now;
    c->sum += roll;
    if (++c->count == 50) { c->baseline = (int32_t)(c->sum / 50); return true; }
    return false;
}
int32_t pose_tolerance(uint16_t adc) {
    if (adc > 4095) adc = 4095;
    return 2000 + (int32_t)((uint32_t)adc * 8000u / 4095u);
}
