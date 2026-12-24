// @flags /O2 /arch:SSE /Gr
/* GAME_TIME_CONVERSION.CPP: game seconds to ticks, rounded (the out-of-line copy;
   hs_game_evaluators.cpp and actor_behavior_vehicle_melee.cpp inline their own) */

#include "base_definitions.h"
#include "x87_round.h"
#include "globals.h"

__declspec(noinline) long game_time_seconds_to_ticks(real seconds);

// Returns the nearest whole tick count for a duration in seconds at the current tick rate.
// @retail 0x1469f0
long game_time_seconds_to_ticks(real seconds)
{
	return real_to_long((real)g_game_time_globals->ticks_per_second * seconds);
}