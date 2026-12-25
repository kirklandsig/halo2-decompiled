// @flags /O2 /arch:SSE /Gr
/* The markers over the teammates of a player on the HUD, as the slayer game draws them. */

#include "base_definitions.h"
#include "globals.h"
#include "game_engine_interface.h"
#include "multiplayer_mode_classes.h"
#include "map_marker_lists.h"
#include "player_queries.h"

/* A player of g_player_records, as the markers read it. */
struct s_hud_marker_player_view
{
	byte field_0[0x2c];
	long unit_index;
	byte field_30[0xc0 - 0x30];
	char team;
	byte field_c1[0x21c - 0xc1];
};

struct s_hud_marker_player_iterator
{
	s_hud_marker_player_view *player;
	s_record_pool *player_pool;
	long player_index;
	long current_slot;
};

/* Asks the engine whether two teams are enemies; without an engine none are. */
PRIVATE __forceinline bool hud_marker_team_is_enemy(short first_team, short second_team)
{
	bool is_enemy = false;
	c_game_engine_interface *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];
	if (engine)
		is_enemy = engine->teams_are_hostile(first_team, second_team);
	return is_enemy;
}

// While the local player has a unit, draws available markers for other players whose teams the
// engine does not consider enemies.
// @retail 0x24dc60
void c_kill_scoring_engine::draw_player_hud(long local_player_index)
{
	if (local_player_index != NONE)
	{
		long viewer_index = g_local_player_assignments->entries[local_player_index];
		if (viewer_index != NONE)
		{
			s_hud_marker_player_view *viewer = (s_hud_marker_player_view *)(g_player_records->data + (viewer_index & 0xffff) * sizeof(s_hud_marker_player_view));
			if (viewer->unit_index != NONE)
			{
				s_hud_marker_player_iterator iterator;
				iterator.player_pool = g_player_records;
				iterator.current_slot = NONE;
				iterator.player_index = NONE;
				while (player_iterator_next((long *)&iterator))
				{
					if (iterator.player_index != viewer_index)
					{
						if (!hud_marker_team_is_enemy(iterator.player->team, viewer->team))
						{
							s_marker_list marker_list;
							if (player_marker_build(iterator.player_index, &marker_list))
								hud_marker_draw_list(&marker_list);
						}
					}
				}
			}
		}
	}
}
