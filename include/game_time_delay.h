/* Scheduling debris removal and delayed dialogue on the game clock. */

#ifndef GAME_TIME_DELAY_H
#define GAME_TIME_DELAY_H

#include "base_definitions.h"
#include "globals.h"
#include "layout_checks.h"

/* time_globals points to an s_game_time_globals. Returns its current tick plus the delay
   rounded to whole ticks at that clock's tick rate. */
PRIVATE __forceinline long game_time_get_delayed_tick(byte const *time_globals, real delay_seconds)
{
	long current_tick = *(long const *)(time_globals + (long)offsetof(s_game_time_globals, game_time));
	real delay_ticks = *(short const *)(time_globals + (long)offsetof(s_game_time_globals, ticks_per_second))
		* delay_seconds;
	long rounded_ticks;
	__asm
	{
		fld delay_ticks
		fistp rounded_ticks
	}
	return current_tick + rounded_ticks;
}

#endif
