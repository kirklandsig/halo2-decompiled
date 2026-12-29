/* Finds the tick of the game clock at which a delay in seconds ends. Dialogue uses it to check the queue.
   Debris creation stores an expiration tick that nothing in the source reads. */

#ifndef GAME_TIME_DELAY_H
#define GAME_TIME_DELAY_H

#include "base_definitions.h"
#include "globals.h"

/* Returns the current tick plus the delay converted at this clock's tick rate. The floating-point
   unit's current mode rounds the delay to whole ticks. */
PRIVATE __forceinline long game_time_get_delayed_tick(s_game_time_globals const *time_globals, real delay_seconds)
{
	long current_tick = time_globals->game_time;
	real delay_ticks = time_globals->ticks_per_second * delay_seconds;
	long rounded_ticks;
	__asm
	{
		fld delay_ticks
		fistp rounded_ticks
	}
	return current_tick + rounded_ticks;
}

#endif
