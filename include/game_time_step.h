/* The length of a tick of the game, for the code that moves objects and applies forces tick by tick. */

#ifndef GAME_TIME_STEP_H
#define GAME_TIME_STEP_H

#include "globals.h"

/* Returns the length of one tick in seconds of game time. */
inline real component_time_step(void)
{
	return g_game_time_globals->seconds_per_tick;
}

#endif
