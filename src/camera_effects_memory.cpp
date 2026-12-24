// @flags /O2 /Gr
/* CAMERA_EFFECTS_MEMORY.CPP: a lifecycle callback (entry 49, initialize) */

#include "base_definitions.h"
#include "game_state_memory.h"
#include "globals.h"

s_game_speed *g_camera_effects_globals;

// Allocates the state of the screen fades, flashes, shakes and rumble in the game state memory.
// @retail 0x153870
void camera_effects_allocate(void)
{
	g_camera_effects_globals = (s_game_speed *)game_state_reserve_block("unknown", "unknown", sizeof(s_game_speed));
}
