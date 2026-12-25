// @flags /O2 /Gr

#include "game_subsystem_callbacks.h"
#include "globals.h"
#include <string.h>
#include "game_bsp_begin.h"

// A new structure has its own cluster numbering. Discard the previous masks before notifying subsystems.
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
