// @flags /O2 /Gr

#include "game_subsystem_callbacks.h"
#include "globals.h"
#include "game_bsp_end.h"

// Unwind in reverse order while the outgoing structure is still current.
// @retail 0x137da0
void game_bsp_end()
{
	for (long i = k_game_subsystem_count - 1; i >= 0; i--)
	{
		if (g_game_subsystem_callback_table[i].bsp_end)
			g_game_subsystem_callback_table[i].bsp_end();
	}
	g_current_game->active_bsp_index = NONE;
}
