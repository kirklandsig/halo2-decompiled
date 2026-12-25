// @flags /O2 /Gr
/* Keeps the screen fade and each local player's camera effects in game state memory. */

#include "base_definitions.h"
#include "game_state_memory.h"
#include "globals.h"
#include "camera_effects_memory.h"

s_game_speed *g_camera_effects_globals;

// Startup reserves one block for the fade, flashes, kicks and shakes.
// @retail 0x153870
void camera_effects_allocate(void)
{
	g_camera_effects_globals = (s_game_speed *)game_state_reserve_block("unknown", "unknown", sizeof(s_game_speed));
}
