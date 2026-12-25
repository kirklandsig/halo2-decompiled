// @flags /O1 /arch:SSE /Gr
/* The matchmaking hopper chosen in the menus, as the window manager remembers it. The lobby screen passes it
   to session_lobby_set_hopper, and matchmaking_hopper_read_map_block reads the hopper's block of game variants. */

#include "base_definitions.h"
#include "screen_widgets.h"
#include "window_channels.h"
#include "window_manager_hopper.h"
#include "record_pool.h"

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
