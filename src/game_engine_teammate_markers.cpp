#include "base_definitions.h"
#include "globals.h"
#include "engine_peer.h"
#include "multiplayer_mode_classes.h"
#include "map_marker_lists.h"

// @flags /O2 /arch:SSE /Gr

struct s_hud_marker_player_view
{
	byte field_0[0x2c];
	long field_2c;
	byte field_30[0xc0 - 0x30];
	char field_c0;
	byte field_c1[0x21c - 0xc1];
};

struct s_hud_marker_player_iterator
{
	s_hud_marker_player_view *field_0;
	s_record_pool *field_4;
	long field_8;
	long field_c;
};

bool player_iterator_next(long *arg_0);

PRIVATE __forceinline bool hud_marker_team_is_enemy(short arg_0, short arg_1)
{
	bool local_0 = false;
	c_engine_peer *local_1 = g_game_engine_table[g_multiplayer_match_state->engine_index];
	if (local_1)
		local_0 = local_1->p27(arg_0, arg_1);
	return local_0;
}

// @retail 0x24dc60
void c_kill_scoring_engine::v36(long arg_0)
{
	if (arg_0 != NONE)
	{
		long local_0 = g_local_player_assignments->entries[arg_0];
		if (local_0 != NONE)
		{
			s_hud_marker_player_view *local_1 = (s_hud_marker_player_view *)(g_player_records->data + (local_0 & 0xffff) * sizeof(s_hud_marker_player_view));
			if (local_1->field_2c != NONE)
			{
				s_hud_marker_player_iterator local_2;
				local_2.field_4 = g_player_records;
				local_2.field_c = NONE;
				local_2.field_8 = NONE;
				while (player_iterator_next((long *)&local_2))
				{
					if (local_2.field_8 != local_0)
					{
						if (!hud_marker_team_is_enemy(local_2.field_0->field_c0, local_1->field_c0))
						{
							s_marker_list local_4;
							if (player_marker_build(local_2.field_8, &local_4))
								hud_marker_draw_list(&local_4);
						}
					}
				}
			}
		}
	}
}
