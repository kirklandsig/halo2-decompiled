// @flags /O2 /arch:SSE /Gr
// Multiplayer keeps a copy of each player's state for replication. The game compares
// requested fields with that copy to decide which updates to send to clients.

#include "base_definitions.h"
#include "globals.h"
#include "multiplayer_mode_classes.h"
#include "simulation_world_and_updates.h"

// The field order is the one used by the player update writer in simulation_unit_events.cpp.
enum
{
	k_player_update_death_marker_flag = 1,
	k_player_update_speed_flag = 2,
	k_player_update_waypoint_flag = 4,
	k_player_update_teleporter_flag = 8,
	k_player_update_statistics_flag = 0x10,
	k_player_update_lives_flag = 0x20,
	k_player_update_betrayer_flag = 0x40,
	k_player_update_respawn_seconds_flag = 0x80,
	k_player_update_vehicle_ban_flag = 0x100,
	k_player_update_active_flag = 0x200,
	k_player_update_sitting_out_flag = 0x400
};

struct s_replicated_player_state
{
	byte waypoint_action;
	byte unknown01[3];
	long respawn_ticks;
	point3f death_position;
	real speed_scale;
	bool is_blocking_teleporter;
	byte unknown19;
	short remaining_life_count;
	long betrayer_slot_index;
	word respawn_seconds;
	bool has_vehicle_entry_ban;
	bool is_active_in_game;
	bool is_sitting_out;
	byte unknown25;
	word connection_statistics[8];
};

CHECK_SIZE(s_replicated_player_state, 0x38);
CHECK_OFFSET(s_replicated_player_state, connection_statistics, 0x26);

// This view reads the same flag bits that apply_player_update sets on the receiving machine.
struct s_player_update_source
{
	short salt;
	word is_active_in_game : 1;
	word : 10;
	word has_vehicle_entry_ban : 1;
	word : 2;
	word is_sitting_out : 1;
	word : 1;
	byte unknown04[0x16c - 4];
	long death_warning_ticks;
	long respawn_seconds;
	byte unknown174[0x19c - 0x174];
	real speed_scale;
	byte unknown1a0[0x1ac - 0x1a0];
	short remaining_life_count;
	byte unknown1ae[2];
	long betrayer_player_index;
};

// The mask selects fields to check and returns the fields written. An empty slot clears it.
// A requested death marker is always sent, even if its values are unchanged.
// On receipt, apply_player_update restarts the marker timer on the client.
// @retail 0x24de80
void c_game_engine::build_player_update(short player_slot, dword *mask, long state_size, s_replicated_player_state *state)
{
	// A slot in the player pool can be empty even below the high water mark.
	long slot = player_slot;
	s_player_update_source *player = 0;
	if (slot != NONE && slot >= 0 && slot < g_player_records->high_water_index)
	{
		s_player_update_source *candidate =
			(s_player_update_source *)(g_player_records->data + g_player_records->size * slot);
		if (candidate->salt != 0)
			player = candidate;
	}

	dword written_mask = 0;
	if (player)
	{
		// Combine the player record with the waypoint and death marker kept by the match.
		long player_index = data_datum_index(g_player_records, slot);
		real speed_multiplier = player->speed_scale;
		byte marker_action = g_multiplayer_match_state->players[slot].waypoint_action;
		long marker_ticks = (short)g_multiplayer_match_state->players[slot].death_marker_duration_ticks;
		point3f marker_position = g_multiplayer_match_state->players[slot].death_position;
		// The warning timer runs while the player blocks a teleporter.
		bool blocks_teleporter = player->death_warning_ticks > 0;
		short lives_left = player->remaining_life_count;
		// Only the slot travels with the update. The client supplies its own record identifier.
		long betrayer_slot = player->betrayer_player_index == NONE ? NONE : player->betrayer_player_index & 0xffff;

		// Send the marker lifetime separately from the countdown displayed in seconds.
		if (*mask & k_player_update_death_marker_flag)
		{
			state->respawn_ticks = marker_ticks;
			state->death_position = marker_position;
			written_mask |= k_player_update_death_marker_flag;
		}
		if ((*mask & k_player_update_speed_flag) && state->speed_scale != speed_multiplier)
		{
			state->speed_scale = speed_multiplier;
			written_mask |= k_player_update_speed_flag;
		}
		if ((*mask & k_player_update_waypoint_flag) && state->waypoint_action != marker_action)
		{
			state->waypoint_action = marker_action;
			written_mask |= k_player_update_waypoint_flag;
		}
		if ((*mask & k_player_update_teleporter_flag) && state->is_blocking_teleporter != blocks_teleporter)
		{
			state->is_blocking_teleporter = blocks_teleporter;
			written_mask |= k_player_update_teleporter_flag;
		}

		// Keep the local scoreboard in sync with the connection samples sent to clients.
		if (*mask & k_player_update_statistics_flag)
		{
			if (simulation_update_player_connection_statistics(player_index,
				(s_player_connection_statistics *)state->connection_statistics))
			{
				enum { k_statistics_long_count = sizeof(state->connection_statistics) / sizeof(long) };
				long *match_stats = &g_multiplayer_match_state->connection_statistics[slot * k_statistics_long_count];
				for (long i = 0; i < k_statistics_long_count; ++i)
					match_stats[i] = ((long *)state->connection_statistics)[i];
				written_mask |= k_player_update_statistics_flag;
			}
		}

		// Report changes to respawning, vehicle access and participation.
		if ((*mask & k_player_update_lives_flag) && state->remaining_life_count != lives_left)
		{
			state->remaining_life_count = lives_left;
			written_mask |= k_player_update_lives_flag;
		}
		if ((*mask & k_player_update_betrayer_flag) && state->betrayer_slot_index != betrayer_slot)
		{
			state->betrayer_slot_index = betrayer_slot;
			written_mask |= k_player_update_betrayer_flag;
		}
		if ((*mask & k_player_update_respawn_seconds_flag) && state->respawn_seconds != player->respawn_seconds)
		{
			state->respawn_seconds = (word)player->respawn_seconds;
			written_mask |= k_player_update_respawn_seconds_flag;
		}
		if ((*mask & k_player_update_vehicle_ban_flag) && state->has_vehicle_entry_ban != player->has_vehicle_entry_ban)
		{
			state->has_vehicle_entry_ban = player->has_vehicle_entry_ban;
			written_mask |= k_player_update_vehicle_ban_flag;
		}
		if ((*mask & k_player_update_active_flag) && state->is_active_in_game != player->is_active_in_game)
		{
			state->is_active_in_game = player->is_active_in_game;
			written_mask |= k_player_update_active_flag;
		}
		if ((*mask & k_player_update_sitting_out_flag) && state->is_sitting_out != player->is_sitting_out)
		{
			state->is_sitting_out = player->is_sitting_out;
			written_mask |= k_player_update_sitting_out_flag;
		}
	}
	*mask = written_mask;
}
