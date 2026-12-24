// @flags /O2 /Gr
/* SCENARIO_RAMP_GLOBALS.CPP: the interpolators' state (g_interpolator_globals) through the
   game's lifecycle: allocated once, cleared for each new map */

#include "base_definitions.h"
#include "game_state_memory.h"
#include "scenario_ramps.h"
#include <string.h>

s_interpolator_globals *g_interpolator_globals;

/* allocates the interpolators' state */
// @retail 0x134d90
void scenario_ramps_initialize(void)
{
	g_interpolator_globals = (s_interpolator_globals *)game_state_reserve_block("unknown", "unknown", sizeof(s_interpolator_globals));
}

// @retail 0x134dd0
void scenario_ramps_dispose(void)
{
	g_interpolator_globals = 0;
}

/* clears every interpolator's state */
// @retail 0x134de0
void scenario_ramps_reset_for_map(void)
{
	if (g_interpolator_globals)
	{
		memset(g_interpolator_globals, 0, sizeof(*g_interpolator_globals));
	}
}
