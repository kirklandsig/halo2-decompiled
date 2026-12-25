// @flags /O2 /Gr
/* Allocates the scripted camera state at startup. Leaving a map clears the local camera modes
   and disables scripted control but keeps the scripted camera state. */
#include "camera_modes.h"
#include "base_definitions.h"
#include "game_state_memory.h"
#include "globals.h"
#include <string.h>
#include "camera_lifecycle.h"

/* the state of the scripted camera; cutscene_camera_motion.cpp has its fields (s_camera_scripting_state) */
struct s_camera_scripting_storage
{
	byte unknown00[0x78];
};

s_camera_mode_globals g_camera_modes;
s_camera_scripting_storage *g_camera_scripting_globals;

// Clears the local camera entries and allocates the scripted camera's state and its enable flag. Both lie in
// the game state, so they are saved and restored with the game.
// @retail 0x1552e0
void camera_initialize(void)
{
	memset(g_camera_modes.data, 0, sizeof(g_camera_modes.data));
	byte *flag = (byte *)game_state_reserve_block("unknown", "unknown", 4);
	*flag = 0;
	g_camera_scripting_enabled = flag;
	g_camera_scripting_globals = (s_camera_scripting_storage *)game_state_reserve_block("unknown", "unknown", sizeof(s_camera_scripting_storage));
}

// Resets the local camera entries and disables scripted camera control when leaving a map.
// @retail 0x155490
void camera_clear_map_state(void)
{
	memset(g_camera_modes.data, 0, sizeof(g_camera_modes.data));
	*g_camera_scripting_enabled = 0;
}
