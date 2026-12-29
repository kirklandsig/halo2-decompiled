// @flags /O2 /arch:SSE /Gr
/* Converts seconds to whole ticks at the current game tick rate, using the floating-point unit's rounding mode. */

#include "base_definitions.h"
#include "x87_round.h"
#include "globals.h"

// Converts seconds to whole ticks at the current game tick rate.
// The conversion is never inlined to match the original's code.
__declspec(noinline) long game_time_seconds_to_ticks(real seconds);

// @retail 0x1469f0
long game_time_seconds_to_ticks(real seconds)
{
	return real_to_long((real)g_game_time_globals->ticks_per_second * seconds);
}
