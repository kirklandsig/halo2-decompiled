// @flags /O2 /arch:SSE /Gr
/* The conversion of a time in seconds to ticks of the game. */

#include "base_definitions.h"
#include "x87_round.h"
#include "globals.h"

__declspec(noinline) long game_time_seconds_to_ticks(real seconds);

// Returns the nearest whole number of ticks for a time in seconds, at the tick rate of the game.
// @retail 0x1469f0
long game_time_seconds_to_ticks(real seconds)
{
	return real_to_long((real)g_game_time_globals->ticks_per_second * seconds);
}