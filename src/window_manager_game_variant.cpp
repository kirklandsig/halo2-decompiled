// @flags /O1 /arch:SSE /Gr
/* WINDOW_MANAGER_GAME_VARIANT.CPP: the game variant the window manager
   remembers at +0x1224: window_manager_set_variant_index (window_manager.cpp) sets it to the
   index of the variant block a hosted game is started with
   (game_variant_block_read) */

#include "base_definitions.h"
#include "screen_widgets.h"
#include "window_channels.h"

/* the chosen game variant's index, or NONE before one is chosen */
// @retail 0x148d30
long window_manager_get_game_variant_index()
{
	long result = NONE;

	if (g_window_manager.has_selected_variant)
	{
		result = g_window_manager.selected_variant_index;
	}
	return result;
}
