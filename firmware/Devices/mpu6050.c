#include "mpu6050.h"

/* Interpret the signed big-endian value without implementation-defined casts. */
static int32_t sample_word(const uint8_t *pair) {
    int32_t high = pair[0];
    if (high >= 128) high -= 256;
    return high * 256 + pair[1];
}

void mpu6050_decode(const uint8_t bytes[14], ImuSample *sample) {
    const uint8_t *acceleration = bytes;
    const uint8_t *rotation = bytes + 8;
    for (size_t axis = 0; axis < 3; ++axis, acceleration += 2, rotation += 2) {
        sample->accel_mg[axis] = sample_word(acceleration) * 1000 / 16384;
        sample->gyro_mdps[axis] = sample_word(rotation) * 1000 / 131;
    }
    sample->temperature_mc = 36530 + sample_word(bytes + 6) * 1000 / 340;
}

/* The game depends on these full-scale settings for its integer units. */
typedef struct { uint8_t reg, value, mask; } Setting;
static const Setting game_settings[] = {
    {0x6b, 0x01, 0x47}, /* awake, PLL X gyro */
    {0x19, 0x09, 0xff}, /* sample divider */
    {0x1a, 0x03, 0x07}, /* digital low-pass filter */
    {0x1b, 0x00, 0x18}, /* gyro +/-250 degrees/s */
    {0x1c, 0x00, 0x18}, /* accelerometer +/-2g */
};

BusResult mpu6050_init(Mpu6050 *device) {
    if (!device || !device->bus.transfer) return BUS_ERROR;
    uint8_t actual;
    BusResult status = device->bus.transfer(device->bus.context, device->address, 0x75, &actual, 1, 1);
    if (status != BUS_OK) return status;
    if (actual != 0x68) return BUS_ERROR;
    for (size_t i = 0; i < sizeof(game_settings) / sizeof(game_settings[0]); ++i) {
        const Setting *setting = &game_settings[i];
        uint8_t requested = setting->value;
        status = device->bus.transfer(device->bus.context, device->address,
                                      setting->reg, &requested, 1, 0);
        if (status != BUS_OK) return status;
        status = device->bus.transfer(device->bus.context, device->address,
                                      setting->reg, &actual, 1, 1);
        if (status != BUS_OK) return status;
        if ((actual & setting->mask) != (setting->value & setting->mask)) return BUS_ERROR;
    }
    return BUS_OK;
}

BusResult mpu6050_read(Mpu6050 *device, ImuSample *sample) {
    if (!device || !sample || !device->bus.transfer) return BUS_ERROR;
    uint8_t bytes[14];
    BusResult result = device->bus.transfer(device->bus.context, device->address, 0x3b, bytes, sizeof(bytes), 1);
    if (result == BUS_OK) mpu6050_decode(bytes, sample);
    return result;
}
