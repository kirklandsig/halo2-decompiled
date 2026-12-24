/* GAME_TIME_STEP.H: the length of one game tick */
#ifndef GAME_TIME_STEP_H
#define GAME_TIME_STEP_H

#include "globals.h"

/* the game's simulation tick length, shared by 0x1d2280, 0x1d24a0 and
   0x10b850 */
inline real component_time_step(void)
{
	return g_game_time_globals->rate;
}

#endif
