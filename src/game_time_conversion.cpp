// @flags /O2 /arch:SSE /Gr
/* The conversion of a time in seconds to ticks of the game. */

#include "base_definitions.h"
#include "x87_round.h"
#include "globals.h"

// Keep the conversion out of line so callers use the same rounding call.
__declspec(noinline) long game_time_seconds_to_ticks(real seconds);

// @retail 0x1469f0
long game_time_seconds_to_ticks(real seconds)
{
	return real_to_long((real)g_game_time_globals->ticks_per_second * seconds);
}
