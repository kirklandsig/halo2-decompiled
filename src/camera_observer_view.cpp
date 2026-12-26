// @flags /O2 /Gr
/* Gives other code the view of a local player as the camera observer last computed it. */

#include "base_definitions.h"
#include "globals.h"

// The local player's view is looked up in a separate call to match the original's code.
__declspec(noinline) s_camera_observer_view *camera_observer_player_get_view_state(long user_index);

// Returns the view of a local player, or 0 if the index is NONE or no level part is loaded.
// @retail 0x16f3a0
s_camera_observer_view *camera_observer_player_get_view_state(long user_index)
{
	s_camera_observer_view *result = 0;

	if (user_index != NONE && g_scenario_loaded_structure != NONE)
		result = &g_camera_observer_cameras[user_index].state;
	return result;
}
