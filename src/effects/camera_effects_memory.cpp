// @flags /O2 /Gr
/* Keeps the screen fade and each local player's camera effects in game state memory. */

#include "base_definitions.h"
#include "game_state_memory.h"
#include "globals.h"
#include "camera_effects_memory.h"

s_camera_effects_globals *g_camera_effects_globals;

// Reserves one block of game state memory for the fade, flashes, kicks and shakes at startup.
// Stores its address in g_camera_effects_globals.
// @retail 0x153870
void camera_effects_allocate(void)
{
	g_camera_effects_globals = (s_camera_effects_globals *)game_state_reserve_block("unknown", "unknown",
		sizeof(s_camera_effects_globals));
}
