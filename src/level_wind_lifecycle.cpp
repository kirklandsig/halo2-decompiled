// @flags /O2 /Gr

#include "level_wind.h"
#include <string.h>
#include "level_wind_lifecycle.h"
#include "vocalization_selection.h"

// Each map starts with empty wind cells and a fresh table of noise samples.
s_level_wind_state g_level_wind;

// @retail 0x11be20
void level_wind_start_map(void)
{
	memset(&g_level_wind, 0, sizeof(g_level_wind));
	g_level_wind.initialized = true;
	level_wind_initialize_noise();
}

// The wind field stays in memory until the next map starts.
// @retail 0x11be40
void level_wind_end_map(void)
{
	g_level_wind.initialized = false;
}
