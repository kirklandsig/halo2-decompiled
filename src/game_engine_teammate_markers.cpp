// @flags /O2 /arch:SSE /Gr
// Teammate markers on the Slayer HUD.

#include "base_definitions.h"
#include "globals.h"
#include "game_engine_interface.h"
#include "multiplayer_mode_classes.h"
#include "map_marker_lists.h"
#include "player_queries.h"

// Returns true if the game engine considers the two teams enemies.
// Without a game engine no team counts as hostile.
PRIVATE __forceinline bool hud_marker_team_is_enemy(short first_team, short second_team)
{
	bool is_enemy = false;
	c_game_engine_interface *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];
	if (engine)
		is_enemy = engine->teams_are_hostile(first_team, second_team);
	return is_enemy;
}

// Draws a marker for each other player whose team the engine does not consider an enemy.
// player_marker_build places it over the player's unit, or for a while where the player died.
// Draws nothing if the local player has no unit.
// @retail 0x24dc60
void c_kill_scoring_engine::draw_player_hud(long local_user_index)
{
	if (local_user_index != NONE)
	{
		long viewer_index = g_local_player_assignments->entries[local_user_index];
		if (viewer_index != NONE)
		{
			s_player_datum *viewer = PLAYER_DATUM_AT(viewer_index);
			if (viewer->unit_index != NONE)
			{
				s_player_iterator iterator;
				iterator.data = g_player_records;
				iterator.index = NONE;
				iterator.datum_index = NONE;
				while (player_iterator_next((long *)&iterator))
				{
					if (iterator.datum_index != viewer_index)
					{
						if (!hud_marker_team_is_enemy(iterator.player->team, viewer->team))
						{
							s_marker_list marker_list;
							if (player_marker_build(iterator.datum_index, &marker_list))
								hud_marker_draw_list(&marker_list);
						}
					}
				}
			}
		}
	}
}
