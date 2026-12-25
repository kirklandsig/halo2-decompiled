// @flags /O2 /Gr
/* The game reserves space once for up to 16 scenario interpolators. Loading a map clears
   their values and timers along with the name from the last successful lookup. */

#include "base_definitions.h"
#include "game_state_memory.h"
#include "scenario_value_interpolation.h"
#include <string.h>
#include "interpolator_globals.h"

s_interpolator_globals *g_interpolator_globals;

// @retail 0x134d90
void interpolators_initialize(void)
{
	g_interpolator_globals = (s_interpolator_globals *)game_state_reserve_block("unknown", "unknown", sizeof(s_interpolator_globals));
}

// @retail 0x134dd0
void interpolators_dispose(void)
{
	g_interpolator_globals = NULL;
}

// @retail 0x134de0
void interpolators_reset_for_map(void)
{
	if (g_interpolator_globals)
	{
		memset(g_interpolator_globals, 0, sizeof(*g_interpolator_globals));
	}
}
