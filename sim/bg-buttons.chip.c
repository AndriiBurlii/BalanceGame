/* Reproducible physical-input fixture. Not part of the game controller. */
#include "chip-api.h"
static pin_t gate, button;
static chip_timer_t timer;
static bool pressed;
static uint32_t seed;
static void pulse(void *unused) {
    (void)unused;
    if (!pin_read(gate)) return;
    pressed = !pressed;
    pin_mode(button, pressed ? OUTPUT_HIGH : INPUT);
    seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
    timer_start(timer, pressed ? 45000u : 80000u + seed % 100000u, false);
}
static void enabled(void *unused, pin_t pin, uint32_t value) {
    (void)unused; (void)pin;
    timer_stop(timer); pressed = false; pin_mode(button, INPUT);
    if (value) { seed = 0xbab1a3u; timer_start(timer, 11000, false); }
}
void chip_init(void) {
    gate = pin_init("GATE", INPUT_PULLDOWN); button = pin_init("BUTTON", INPUT);
    timer_config_t config = {.callback = pulse}; timer = timer_init(&config);
    pin_watch_config_t watch = {.edge = BOTH, .pin_change = enabled}; pin_watch(gate, &watch);
}
