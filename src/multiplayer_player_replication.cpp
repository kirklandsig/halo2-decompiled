// @flags /O2 /arch:SSE /Gr
// Multiplayer keeps a copy of each player's state for replication. The game compares
// requested fields with that copy to decide which updates to send to clients.

#include "base_definitions.h"
#include "globals.h"
#include "multiplayer_mode_classes.h"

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

// The mask selects fields to check and returns the fields written. An empty slot clears it.
// Bit 0 always includes the death marker when requested, even if its values are unchanged.
// On receipt, v19 restarts the marker timer on the client.
// @retail 0x24de80
void c_game_engine::v18(short player_slot, dword *mask, long state_size, s_replicated_player_state *state)
{
	long slot = player_slot;
	s_player_update_source *player = 0;
	if (slot != NONE && slot >= 0 && slot < g_player_records->high_water_index)
	{
		s_player_update_source *candidate = (s_player_update_source *)(g_player_records->data + g_player_records->size * slot);
		if (candidate->salt != 0)
			player = candidate;
	}
	dword written_mask = 0;
	if (player)
	{
		long player_index = data_datum_index(g_player_records, slot);
		real speed_multiplier = player->speed_scale;
		byte marker_action = g_multiplayer_match_state->players[slot].marker_state;
		long marker_ticks = (short)g_multiplayer_match_state->players[slot].death_marker_duration_ticks;
		point3f marker_position = g_multiplayer_match_state->players[slot].v;
		bool blocks_teleporter = player->teleporter_block_ticks > 0;
		short lives_left = player->remaining_life_count;
		// Only the slot travels with the update. The client supplies its own record identifier.
		long betrayer_slot = player->last_betrayer_index == NONE ? NONE : player->last_betrayer_index & 0xffff;
		if (*mask & 1)
		{
			state->respawn_ticks = marker_ticks;
			state->death_position = marker_position;
			written_mask |= 1;
		}
		if ((*mask & 2) && state->speed_scale != speed_multiplier)
		{
			state->speed_scale = speed_multiplier;
			written_mask |= 2;
		}
		if ((*mask & 4) && state->waypoint_action != marker_action)
		{
			state->waypoint_action = marker_action;
			written_mask |= 4;
		}
		if ((*mask & 8) && state->is_blocking_teleporter != blocks_teleporter)
		{
			state->is_blocking_teleporter = blocks_teleporter;
			written_mask |= 8;
		}
		if (*mask & 0x10)
		{
			if (simulation_update_player_connection_statistics(player_index, (s_player_connection_statistics *)state->connection_statistics))
			{
				long *match_stats = &g_multiplayer_match_state->connection_statistics[slot * 4];
				for (long i = 0; i < 4; ++i)
					match_stats[i] = ((long *)state->connection_statistics)[i];
				written_mask |= 0x10;
			}
		}
		if ((*mask & 0x20) && state->remaining_life_count != lives_left)
		{
			state->remaining_life_count = lives_left;
			written_mask |= 0x20;
		}
		if ((*mask & 0x40) && state->betrayer_slot_index != betrayer_slot)
		{
			state->betrayer_slot_index = betrayer_slot;
			written_mask |= 0x40;
		}
		if ((*mask & 0x80) && state->respawn_time != player->respawn_time)
		{
			state->respawn_time = (word)player->respawn_time;
			written_mask |= 0x80;
		}
		if ((*mask & 0x100) && state->has_vehicle_entry_ban != player->has_vehicle_entry_ban)
		{
			state->has_vehicle_entry_ban = player->has_vehicle_entry_ban;
			written_mask |= 0x100;
		}
		if ((*mask & 0x200) && state->is_active_in_game != player->is_active_in_game)
		{
			state->is_active_in_game = player->is_active_in_game;
			written_mask |= 0x200;
		}
		if ((*mask & 0x400) && state->is_sitting_out != player->is_sitting_out)
		{
			state->is_sitting_out = player->is_sitting_out;
			written_mask |= 0x400;
		}
	}
	*mask = written_mask;
}
