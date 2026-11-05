#include "button.h"
bool button_poll(GameButton *b, bool pressed, uint32_t now) {
    if (pressed != b->raw) { b->raw = pressed; b->changed = now; }
    /* Millisecond ticks are quantized: 31 elapsed tick boundaries ensure at
       least 30 ms of observed stable level on the simulation clock. */
    if (pressed != b->stable && now - b->changed >= 31) {
        b->stable = pressed;
        return pressed;
    }
    return false;
}
