// @flags /O2 /arch:SSE /Gr
// Multiplayer keeps a copy of each player's state for replication. The game compares
// requested fields with that copy to decide which updates to send to clients.

#include "base_definitions.h"
#include "player_update_fields.h"
#include "globals.h"
#include "multiplayer_mode_classes.h"
#include "game_engine_shared_rules.h"
#include "simulation_world_and_updates.h"

/* The host compares bool flags and a real speed. The receiver's s_player_update copies
   the speed bits and reads byte flags. s_game_engine_player_update encodes individual statistics. */
struct s_replicated_player_state
{
	byte waypoint_action;
	byte unknown01[3];
	long death_marker_duration_ticks;
	point3f death_position;
	real speed_scale;
	bool has_teleporter_warning;
	byte unknown19;
	short remaining_life_count;
	long betrayer_slot_index;
	word respawn_seconds;
	bool has_vehicle_entry_ban;
	bool connected;
	bool respawn_held;
	byte unknown25;
	s_player_connection_statistics connection_statistics;
};

CHECK_SIZE(s_replicated_player_state, 0x38);
CHECK_OFFSET(s_replicated_player_state, connection_statistics, 0x26);

// This view reads the same flag bits that apply_player_update sets on the receiving machine.
struct s_player_update_source
{
	short salt;
	word connected : 1;
	word : 10;
	word has_vehicle_entry_ban : 1;
	word : 2;
	word respawn_held : 1;
	word : 1;
	byte unknown04[0x16c - 4];
	long death_warning_ticks;  /* Rises while blocking a teleporter and falls one tick at a time afterward, as in s_player_datum. */
	long respawn_seconds;
	byte unknown174[0x19c - 0x174];
	real speed_scale;
	byte unknown1a0[0x1ac - 0x1a0];
	short remaining_life_count;
	byte unknown1ae[2];
	long betrayer_player_index;
};

// Builds a player update for clients by comparing the requested fields with the saved state.
// The mask returns the fields written. An empty slot clears it. A requested death marker always goes out,
// even if unchanged, because apply_player_update restarts the marker timer on the client.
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
		bool teleporter_warning_active = player->death_warning_ticks > 0;
		short lives_left = player->remaining_life_count;
		// Only the slot travels with the update. The client supplies its own record identifier.
		long betrayer_slot = player->betrayer_player_index == NONE ? NONE : player->betrayer_player_index & k_record_pool_index_mask;

		// Send the marker lifetime separately from the countdown displayed in seconds.
		if (*mask & k_player_update_death_marker_flag)
		{
			state->death_marker_duration_ticks = marker_ticks;
			state->death_position = marker_position;
			written_mask |= k_player_update_death_marker_flag;
		}
		if ((*mask & k_player_update_speed_multiplier_flag) && state->speed_scale != speed_multiplier)
		{
			state->speed_scale = speed_multiplier;
			written_mask |= k_player_update_speed_multiplier_flag;
		}
		if ((*mask & k_player_update_waypoint_action_flag) && state->waypoint_action != marker_action)
		{
			state->waypoint_action = marker_action;
			written_mask |= k_player_update_waypoint_action_flag;
		}
		if ((*mask & k_player_update_teleporter_warning_flag) && state->has_teleporter_warning != teleporter_warning_active)
		{
			state->has_teleporter_warning = teleporter_warning_active;
			written_mask |= k_player_update_teleporter_warning_flag;
		}

		// The local scoreboard uses the same connection samples sent to clients.
		if (*mask & k_player_update_connection_statistics_flag)
		{
			if (simulation_update_player_connection_statistics(player_index, &state->connection_statistics))
			{
				// The scoreboard copy moves four bytes at a time, including the optional samples.
				long *match_stats = (long *)&g_multiplayer_match_state->connection_statistics[slot];
				for (long i = 0; i < k_connection_statistics_longs; ++i)
					match_stats[i] = ((long *)&state->connection_statistics)[i];
				written_mask |= k_player_update_connection_statistics_flag;
			}
		}

		// Report changes to respawning, vehicle access and connection status.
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
		if ((*mask & k_player_update_connected_flag) && state->connected != player->connected)
		{
			state->connected = player->connected;
			written_mask |= k_player_update_connected_flag;
		}
		if ((*mask & k_player_update_respawn_hold_flag) && state->respawn_held != player->respawn_held)
		{
			state->respawn_held = player->respawn_held;
			written_mask |= k_player_update_respawn_hold_flag;
		}
	}
	*mask = written_mask;
}
