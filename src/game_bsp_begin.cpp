// @flags /O2 /Gr

#include "game_subsystem_callbacks.h"
#include "globals.h"
#include <string.h>
#include "game_bsp_begin.h"

// Starts play in the newly loaded section of the level (the structure BSP).
// Notifies the game subsystems in startup order.
// Clears the previous cluster masks before the callbacks because each structure numbers its own clusters.
// @retail 0x137d40
void game_bsp_begin()
{
	s_current_game *game = g_current_game;
	memset(game->visible_clusters, 0, sizeof(game->visible_clusters));
	memset(game->locally_visible_clusters, 0, sizeof(game->locally_visible_clusters));
	memset(game->active_clusters, 0, sizeof(game->active_clusters));
	game->active_bsp_index = g_scenario_loaded_structure;
	for (dword i = 0; i < k_game_subsystem_count; i++)
	{
		if (g_game_subsystem_callback_table[i].bsp_begin)
			g_game_subsystem_callback_table[i].bsp_begin();
	}
}
