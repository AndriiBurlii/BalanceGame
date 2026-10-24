#include "pose.h"
#include <math.h>
#include <string.h>

bool pose_roll(const int32_t a[3], int32_t *roll) {
    float x = (float)a[0], y = (float)a[1], z = (float)a[2];
    float norm2 = x*x + y*y + z*z;
    if (norm2 < 850.0f*850.0f || norm2 > 1150.0f*1150.0f) return false;
    float degrees = atan2f((float)y, (float)z) * (180000.0f / 3.14159265358979323846f);
    if (!isfinite(degrees) || degrees < -45000.0f || degrees > 45000.0f) return false;
    *roll = (int32_t)(degrees + (degrees >= 0 ? 0.5f : -0.5f));
    return true;
}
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
