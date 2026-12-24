/* The tick at which a delay ends, for code that keeps such a tick and compares it with the game time. */

#ifndef GAME_TIME_DELAY_H
#define GAME_TIME_DELAY_H

#include "base_definitions.h"

/* Returns the tick that is delay_seconds after now, rounded to the nearest one. time_globals is
   g_game_time_globals, with ticks_per_second at +2 and game_time at +8. */
PRIVATE __forceinline long game_time_get_delayed_tick(byte const *time_globals, real delay_seconds)
{
    long current_tick = *(long const *)(time_globals + 8);
    real delay_ticks = *(short const *)(time_globals + 2) * delay_seconds;
    long rounded_ticks;
    __asm
    {
        fld delay_ticks
        fistp rounded_ticks
    }
    return current_tick + rounded_ticks;
}

#endif
