// @flags /O2 /Gr
/* the memory of the camera effects of camera_effects.cpp */

#include "base_definitions.h"
#include "game_state_memory.h"
#include "globals.h"

s_game_speed *g_camera_effects_globals;

// Reserves the state of the screen fade and of the flashes, kicks and shakes in the game state memory. It is
// called once at startup.
// @retail 0x153870
void camera_effects_allocate(void)
{
	g_camera_effects_globals = (s_game_speed *)game_state_reserve_block("unknown", "unknown", sizeof(s_game_speed));
}
