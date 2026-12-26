// @flags /O2 /Gr

#include "level_wind.h"
#include <string.h>
#include "level_wind_lifecycle.h"
#include "vocalization_selection.h"

// The level's wind state and the callbacks the game uses when it enters and leaves a map.
s_level_wind_state g_level_wind;

// Clears the wind state for a new map and fills its noise table.
// @retail 0x11be20
void level_wind_start_map(void)
{
	memset(&g_level_wind, 0, sizeof(g_level_wind));
	g_level_wind.initialized = true;
	level_wind_initialize_noise();
}

// Marks the wind state as no longer initialized. The wind field stays in memory until the next map starts.
// @retail 0x11be40
void level_wind_end_map(void)
{
	g_level_wind.initialized = false;
}
