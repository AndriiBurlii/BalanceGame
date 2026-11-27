/* Host-only execution trace. This is not a Wokwi capture. */
#include "game.h"
#include <stdio.h>
int main(void) {
    Game g;
    game_init(&g);
    game_calibrate_begin(&g);
    game_calibrate_end(&g,true,0);
    game_sample(&g,0,0,true);
    if (!game_start(&g,0,6000)) return 1;
    puts("time_ms,roll_mdeg,state,completed,hold_ms,outcome");
    for (uint32_t t=20;t<=14100;t+=20) {
        int32_t roll = t<4900 ? 0 : t<4940 ? 7000 :
                       t<7980 ? 0 : t<11020 ? 15000 : -15000;
        game_sample(&g,t,roll,true);
        game_tick(&g,t);
        printf("%lu,%ld,%s,%u,%lu,%s\n",(unsigned long)t,(long)roll,
               game_state_name(g.state),g.completed,(unsigned long)game_hold_ms(&g,t),
               g.result_pending ? game_outcome_name((GameOutcome)g.result.outcome) : "");
    }
    return g.completed==3 ? 0 : 2;
}
