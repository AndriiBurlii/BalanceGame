#ifndef PROJECT_RUNTIME_H
#define PROJECT_RUNTIME_H
#include "game.h"
void runtime_init(void);
void runtime_poll(void);
const Game *runtime_game(void);
#endif
