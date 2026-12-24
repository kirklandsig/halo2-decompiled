// @flags /O2 /Gr
/* CAMERA_OBSERVER_VIEW.CPP: the state of a local player. Decompiled by lane R for
   the effects (0x176210). */

#include "base_definitions.h"
#include "globals.h"

__declspec(noinline) s_player_state *camera_observer_player_get_view_state(long index);

// Returns the current view of a local player, or 0 if there is no player or no structure is loaded.
// @retail 0x16f3a0
s_player_state *camera_observer_player_get_view_state(long index)
{
	s_player_state *result = 0;

	if (index != NONE && g_scenario_loaded_structure != NONE)
		result = &g_camera_observer_cameras[index].state;
	return result;
}
