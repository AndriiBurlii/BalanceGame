#ifndef BALANCE_BUTTON_H
#define BALANCE_BUTTON_H
#include <stdbool.h>
#include <stdint.h>
typedef struct { uint32_t changed; bool raw, stable; } GameButton;
bool button_poll(GameButton *, bool pressed, uint32_t now);
#endif
