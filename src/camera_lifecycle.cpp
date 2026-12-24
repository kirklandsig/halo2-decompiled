#include "camera_modes.h"
// @flags /O2 /Gr
/* CAMERA_LIFECYCLE.CPP: the lifecycle callbacks of entry 35 */

#include "base_definitions.h"
#include "game_state_memory.h"
#include "globals.h"
#include <string.h>

struct s_unknown_78
{
	byte unknown00[0x78];
};

s_camera_mode_globals g_camera_modes;
s_unknown_78 *g_camera_scripting_globals;

// Clears the local camera entries and allocates the scripted camera state and its enable flag.
// @retail 0x1552e0
void camera_initialize(void)
{
	memset(g_camera_modes.data, 0, sizeof(g_camera_modes.data));
	byte *flag = (byte *)game_state_reserve_block("unknown", "unknown", 4);
	*flag = 0;
	g_camera_scripting_enabled = flag;
	g_camera_scripting_globals = (s_unknown_78 *)game_state_reserve_block("unknown", "unknown", sizeof(s_unknown_78));
}

// Resets the local camera entries and disables scripted camera control when leaving a map.
// @retail 0x155490
void camera_clear_map_state(void)
{
	memset(g_camera_modes.data, 0, sizeof(g_camera_modes.data));
	*g_camera_scripting_enabled = 0;
}
