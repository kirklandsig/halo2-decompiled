// @flags /O2 /Gr
/* Allocates the scripted camera state at startup. Leaving a map clears the local camera modes
   and disables scripted control but keeps the scripted camera state. */
#include "camera_modes.h"
#include "base_definitions.h"
#include "game_state_memory.h"
#include "globals.h"
#include <string.h>
#include "camera_lifecycle.h"

s_camera_mode_globals g_camera_modes;
s_camera_scripting_storage *g_camera_scripting_globals;

// Clears the whole local camera table, including the control mode. Allocates the scripted camera's state
// and a separate enable flag. Both are saved and restored with the game. camera_scripting_set_enabled
// sets both the separate flag and the state's is_enabled field.
// @retail 0x1552e0
void camera_initialize(void)
{
	memset(g_camera_modes.data, 0, sizeof(g_camera_modes.data));
	// The saved game reserves a whole dword for the enable byte.
	byte *scripting_enabled = (byte *)game_state_reserve_block("unknown", "unknown", (long)sizeof(dword));
	*scripting_enabled = 0;
	g_camera_scripting_enabled = scripting_enabled;
	g_camera_scripting_globals = (s_camera_scripting_storage *)game_state_reserve_block(
		"unknown", "unknown", sizeof(s_camera_scripting_storage));
}

// Clears the whole local camera table and the separate scripting enable flag when leaving a map.
// Leaves the scripted camera's state, including is_enabled, intact.
// @retail 0x155490
void camera_clear_map_state(void)
{
	memset(g_camera_modes.data, 0, sizeof(g_camera_modes.data));
	*g_camera_scripting_enabled = 0;
}
