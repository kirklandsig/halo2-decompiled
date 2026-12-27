// @flags /O1 /arch:SSE /Gr
/* The window manager remembers the matchmaking playlist (hopper) chosen in the menus. When the player
   chooses the last playlist again, the lobby checks whether the party can enter it before
   starting the countdown. */

#include "base_definitions.h"
#include "window_channels.h"
#include "window_manager_hopper.h"

/* Returns the chosen hopper's index, or NONE if the selection is unset or cleared. */
// @retail 0x148d30
long window_manager_get_hopper_index()
{
	long result = NONE;

	if (g_window_manager.has_selected_hopper)
	{
		result = g_window_manager.selected_hopper_index;
	}
	return result;
}
