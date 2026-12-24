#include "base_definitions.h"
#include "globals.h"
#include "multiplayer_mode_classes.h"

// @flags /O2 /arch:SSE /Gr

struct s_replicated_player_state
{
	byte waypoint_action;
	byte field_1[3];
	long respawn_ticks;
	point3f death_position;
	real speed_scale;
	bool is_blocking_teleporter;
	byte field_19;
	short remaining_life_count;
	long betrayer_slot_index;
	word respawn_time;
	bool has_vehicle_entry_ban;
	bool is_active_in_game;
	bool is_sitting_out;
	byte field_25;
	word connection_statistics[8];
};

struct s_player_update_source
{
	short salt;
	word is_active_in_game : 1;
	word : 10;
	word has_vehicle_entry_ban : 1;
	word : 2;
	word is_sitting_out : 1;
	word : 1;
	byte field_4[0x16c - 4];
	long teleporter_block_ticks;
	long respawn_time;
	byte field_174[0x19c - 0x174];
	real speed_scale;
	byte field_1a0[0x1ac - 0x1a0];
	short remaining_life_count;
	byte field_1ae[2];
	long last_betrayer_index;
};

struct s_player_connection_statistics;
bool simulation_update_player_connection_statistics(long player_index, s_player_connection_statistics *entry);

// @retail 0x24de80
void c_game_engine::v18(short arg_0, dword *arg_1, long arg_2, s_replicated_player_state *arg_3)
{
	long local_0 = arg_0;
	s_player_update_source *local_1 = 0;
	if (local_0 != NONE && local_0 >= 0 && local_0 < g_player_records->high_water_index)
	{
		s_player_update_source *local_2 = (s_player_update_source *)(g_player_records->data + g_player_records->size * local_0);
		if (local_2->salt != 0)
			local_1 = local_2;
	}
	dword local_3 = 0;
	if (local_1)
	{
		long local_4 = data_datum_index(g_player_records, local_0);
		real local_7 = local_1->speed_scale;
		byte local_8 = g_multiplayer_match_state->players[local_0].marker_state;
		long local_5 = (short)g_multiplayer_match_state->players[local_0].death_marker_duration_ticks;
		point3f local_6 = g_multiplayer_match_state->players[local_0].v;
		bool local_9 = local_1->teleporter_block_ticks > 0;
		short local_10 = local_1->remaining_life_count;
		long local_11 = local_1->last_betrayer_index == NONE ? NONE : local_1->last_betrayer_index & 0xffff;
		if (*arg_1 & 1)
		{
			arg_3->respawn_ticks = local_5;
			arg_3->death_position = local_6;
			local_3 |= 1;
		}
		if ((*arg_1 & 2) && arg_3->speed_scale != local_7)
		{
			arg_3->speed_scale = local_7;
			local_3 |= 2;
		}
		if ((*arg_1 & 4) && arg_3->waypoint_action != local_8)
		{
			arg_3->waypoint_action = local_8;
			local_3 |= 4;
		}
		if ((*arg_1 & 8) && arg_3->is_blocking_teleporter != local_9)
		{
			arg_3->is_blocking_teleporter = local_9;
			local_3 |= 8;
		}
		if (*arg_1 & 0x10)
		{
			if (simulation_update_player_connection_statistics(local_4, (s_player_connection_statistics *)arg_3->connection_statistics))
			{
				long *local_13 = &g_multiplayer_match_state->connection_statistics[local_0 * 4];
				for (long local_12 = 0; local_12 < 4; ++local_12)
					local_13[local_12] = ((long *)arg_3->connection_statistics)[local_12];
				local_3 |= 0x10;
			}
		}
		if ((*arg_1 & 0x20) && arg_3->remaining_life_count != local_10)
		{
			arg_3->remaining_life_count = local_10;
			local_3 |= 0x20;
		}
		if ((*arg_1 & 0x40) && arg_3->betrayer_slot_index != local_11)
		{
			arg_3->betrayer_slot_index = local_11;
			local_3 |= 0x40;
		}
		if ((*arg_1 & 0x80) && arg_3->respawn_time != local_1->respawn_time)
		{
			arg_3->respawn_time = (word)local_1->respawn_time;
			local_3 |= 0x80;
		}
		if ((*arg_1 & 0x100) && arg_3->has_vehicle_entry_ban != local_1->has_vehicle_entry_ban)
		{
			arg_3->has_vehicle_entry_ban = local_1->has_vehicle_entry_ban;
			local_3 |= 0x100;
		}
		if ((*arg_1 & 0x200) && arg_3->is_active_in_game != local_1->is_active_in_game)
		{
			arg_3->is_active_in_game = local_1->is_active_in_game;
			local_3 |= 0x200;
		}
		if ((*arg_1 & 0x400) && arg_3->is_sitting_out != local_1->is_sitting_out)
		{
			arg_3->is_sitting_out = local_1->is_sitting_out;
			local_3 |= 0x400;
		}
	}
	*arg_1 = local_3;
}
