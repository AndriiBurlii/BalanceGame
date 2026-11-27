#include "button.h"
bool button_poll(GameButton *b, bool pressed, uint32_t now) {
    if (pressed != b->raw) { b->raw = pressed; b->changed = now; }
    if (pressed != b->stable && now - b->changed >= 30) {
        b->stable = pressed;
        return pressed;
    }
    return false;
}
