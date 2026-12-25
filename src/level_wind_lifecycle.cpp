// @flags /O2 /Gr
/* The wind state of a level (level_wind.h) and the two callbacks that set it up when a map is
   entered and put it out of use when the map is left. */

#include "level_wind.h"
#include <string.h>
#include "level_wind_lifecycle.h"
#include "vocalization_selection.h"

s_level_wind_state g_level_wind;

// Clears the wind state for a new map and fills its noise table.
// @retail 0x11be20
void level_wind_start_map(void)
{
	memset(&g_level_wind, 0, sizeof(g_level_wind));
	g_level_wind.initialized = true;
	level_wind_initialize_noise();
}

// Marks the wind state as not in use when a map is left. Its contents stay until the next map.
// @retail 0x11be40
void level_wind_end_map(void)
{
	g_level_wind.initialized = false;
}
