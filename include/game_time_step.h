/* GAME_TIME_STEP.H: the length of one game tick */
#ifndef GAME_TIME_STEP_H
#define GAME_TIME_STEP_H

#include "globals.h"

/* the game's simulation tick length, shared by havok_phantom_compute_velocity_change,
   havok_component_apply_phantom_forces and item_update_motion */
inline real component_time_step(void)
{
	return g_game_time_globals->rate;
}

#endif
