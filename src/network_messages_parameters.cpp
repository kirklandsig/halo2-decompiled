// @flags /O2 /Gr
/* Peers request changes to session settings, and the host sends the resulting settings back.
   The messages also carry the party's join destination, the start countdown and acknowledgements of mode changes.
   Start at network_message_types_register_session_parameters, near the end. It pairs each message's encoder,
   which writes the message to a bit stream, with its decoder. A decoder returns false if the stream ends early
   or a value it checks is out of range. */

#include "base_definitions.h"
#include "bitstream.h"
#include "bitstream_vectors.h"
#include "network_message_types.h"
#include "network_session_records.h"
#include <string.h>
#include "network_session_codecs.h"
#include "value_limits.h"

#include "session_parameters_update.h"
#include "network_session_messages.h"
#include "session_states.h"
#include "matchmaking_hopper.h"
#include "game_loop.h"

// Writes the host's session settings, either all of them or the changes since a baseline. The baseline is the
// version of the settings that the receiver needs before it can apply the changes. A full update has NONE.
// The host sets a bit for each group that differs from the baseline. The listing ID, summary, round ID, roster
// and destination have a second bit. The host leaves it clear to mark the old value absent.
// @retail 0x000af890
void __stdcall message_parameters_update_encode(s_bitstream *stream, long size, s_message_parameters_update *message)
{
	long i;

	bitstream_write_buffer(stream, message->header.data, k_session_id_bits);
	bitstream_write_number(stream, message->update_version, k_long_bits);
	if (message->base_version == NONE)
	{
		stream_write_bit(stream, true);
	}
	else
	{
		stream_write_bit(stream, false);
		bitstream_write_number(stream, message->base_version, k_long_bits);
	}

	// What the session does, who may join it, and its size.
	stream_write_bit(stream, message->has_mode_update);
	if (message->has_mode_update)
	{
		stream_write_bit(stream, message->requires_mode_acknowledgement);
		bitstream_write_number(stream, message->mode_change_count, k_long_bits);
		stream_write_checked(stream, message->mode, k_session_mode_bits);
	}

	stream_write_bit(stream, message->has_language);
	if (message->has_language)
	{
		stream_write_checked(stream, message->language, k_language_bits);
	}

	stream_write_bit(stream, message->has_privacy);
	if (message->has_privacy)
	{
		stream_write_checked(stream, message->privacy, k_privacy_bits);
	}

	stream_write_bit(stream, message->has_listing_update);
	if (message->has_listing_update)
	{
		stream_write_bit(stream, message->has_listing_id);
		if (message->has_listing_id)
			bitstream_write_buffer(stream, message->listing_id, k_session_id_bits);
	}

	// Four bits cover machine and player limits of 1 through 16 by storing each limit minus one.
	stream_write_bit(stream, message->has_capacity_limits);
	if (message->has_capacity_limits)
	{
		stream_write_checked(stream, message->max_member_count - 1, k_session_index_bits);
		stream_write_checked(stream, message->max_player_count - 1, k_session_index_bits);
	}

	// What the party wants to do and how far matchmaking is.
	// A hopper is a matchmaking playlist. Its index travels as index plus one, so zero means NONE.
	stream_write_bit(stream, message->has_party_purpose);
	if (message->has_party_purpose)
		stream_write_checked(stream, message->party_purpose, k_party_purpose_bits);

	stream_write_bit(stream, message->has_end_request_update);
	if (message->has_end_request_update)
		stream_write_bit(stream, message->is_end_requested);

	stream_write_bit(stream, message->has_hopper_update);
	if (message->has_hopper_update)
		stream_write_checked(stream, message->hopper_index + 1, k_hopper_index_bits);

	stream_write_bit(stream, message->has_stop_request_update);
	if (message->has_stop_request_update)
		stream_write_bit(stream, message->is_matchmaking_stop_requested);

	stream_write_bit(stream, message->has_matchmaking_progress);
	if (message->has_matchmaking_progress)
	{
		stream_write_checked(stream, message->progress_kind, k_matchmaking_progress_bits);
		dword kind = message->progress_kind;
		if (kind == _matchmaking_progress_searching)
		{
			stream_write_checked(stream, message->search_step, k_search_step_bits);
			stream_write_checked(stream, message->maximum_search_step, k_search_step_bits);
			stream_write_checked(stream, message->valid_result_count, k_search_result_count_bits);
			stream_write_checked(stream, message->public_player_count, k_search_player_count_bits);
		}
		if (kind == _matchmaking_progress_gathering)
			stream_write_checked(stream, message->remaining_gather_time, k_progress_time_bits);
		if (kind == _matchmaking_progress_waiting_to_start)
			stream_write_checked(stream, message->remaining_start_time, k_progress_time_bits);
	}

	stream_write_bit(stream, message->has_lobby_status_update);
	if (message->has_lobby_status_update)
		stream_write_checked(stream, message->lobby_status_code, k_lobby_status_bits);

	// The summary lists the parties and players for matchmaking, including those still on their way into the match.
	// The round ID is the key for registering the match with the online service.
	// The summary precedes the round ID in the stream, but follows it in the record.
	stream_write_bit(stream, message->has_summary_update);
	if (message->has_summary_update)
	{
		stream_write_bit(stream, message->has_roster_summary);
		if (message->has_roster_summary)
			session_summary_encode((s_session_summary *)message->roster_summary, stream);
	}

	stream_write_bit(stream, message->has_round_update);
	if (message->has_round_update)
	{
		stream_write_bit(stream, message->has_round_id);
		if (message->has_round_id)
			bitstream_write_buffer(stream, message->round_id, k_session_id_bits);
	}

	// The game to play: its map, game ID, random seed, kind of simulation, rules, name and roster.
	stream_write_bit(stream, message->has_map_update);
	if (message->has_map_update)
	{
		bitstream_write_number(stream, message->campaign_id, k_long_bits);
		bitstream_write_number(stream, message->map_id, k_long_bits);
		i = 0;
		do
		{
			byte character = message->scenario_path[i];
			bitstream_write_number(stream, character, k_character_bits);
			if (!character)
				break;
			i++;
		} while (i < (long)NUMBEROF(message->scenario_path));
	}

	stream_write_bit(stream, message->has_game_id);
	if (message->has_game_id)
		bitstream_write_buffer(stream, message->game_id, k_session_id_bits);

	// The seed gives every machine the same starting random state.
	stream_write_bit(stream, message->has_initial_random_state);
	if (message->has_initial_random_state)
		bitstream_write_number(stream, message->initial_random_state, k_long_bits);

	stream_write_bit(stream, message->has_simulation_kind);
	if (message->has_simulation_kind)
		stream_write_checked(stream, message->simulation_kind, k_simulation_kind_bits);

	stream_write_bit(stream, message->has_multiplayer_rules);
	if (message->has_multiplayer_rules)
		game_variant_encode(stream, message->multiplayer_rules);

	stream_write_bit(stream, message->has_name);
	if (message->has_name)
	{
		for (i = 0; i < (long)NUMBEROF(message->replicated_name); i++)
		{
			word value = message->replicated_name[i];
			bitstream_write_number(stream, value, k_stream_word_bits);
			if (!value)
				break;
		}
	}

	stream_write_bit(stream, message->has_roster_update);
	if (message->has_roster_update)
	{
		stream_write_bit(stream, message->has_game_roster);
		if (message->has_game_roster)
		{
			// The mask selects machine addresses. Each player slot has its own presence bit.
			stream_write_checked(stream, message->game_machine_mask, k_session_mask_bits);
			for (i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
			{
				if (message->game_machine_mask & (1 << i))
					bitstream_write_buffer(stream, message->addresses[i], k_machine_address_bits);
			}

			// Players who leave keep their identity and settings on the roster.
			for (i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
			{
				s_message_parameters_update_player *entry = &message->game_players[i];
				stream_write_bit(stream, entry->is_present);
				if (entry->is_present)
				{
					stream_write_bit(stream, entry->has_left);
					if (!entry->has_left)
					{
						bitstream_write_buffer(stream, entry->address, k_machine_address_bits);
						stream_write_checked(stream, entry->local_user_index, k_machine_player_slot_bits);
						stream_write_checked(stream, entry->controller_index, k_controller_index_bits);
					}
					bitstream_write_buffer(stream, entry->user_identity, k_user_id_bits);
					player_properties_encode(stream, entry->player_properties);
				}
			}
		}
	}

	// What the leader does, the countdown, where the party goes next, and the voice relay.
	// The relay is the member that passes voice chat on to the others.
	stream_write_bit(stream, message->has_editing_status);
	if (message->has_editing_status)
		stream_write_bit(stream, message->leader_is_editing);

	stream_write_bit(stream, message->has_difficulty_update);
	if (message->has_difficulty_update)
		stream_write_checked(stream, message->selected_difficulty + 1, k_difficulty_bits);

	// Only a player delay identifies who held up the start.
	stream_write_bit(stream, message->has_countdown_update);
	if (message->has_countdown_update)
	{
		stream_write_bit(stream, message->is_countdown_active);
		stream_write_checked(stream, message->countdown_time, k_countdown_seconds_bits);
		stream_write_checked(stream, message->countdown_mode, k_countdown_delay_bits);
		if (message->countdown_mode == _countdown_delay_by_player || message->countdown_mode == _countdown_delay_by_machines)
			stream_write_checked(stream, message->countdown_time_at_delay, k_countdown_seconds_bits);
		if (message->countdown_mode == _countdown_delay_by_player)
			bitstream_write_buffer(stream, message->delaying_player_id, k_user_id_bits);
	}

	stream_write_bit(stream, message->has_destination_update);
	if (message->has_destination_update)
	{
		stream_write_bit(stream, message->has_join_destination);
		if (message->has_join_destination)
			session_destination_encode(&message->join_destination, stream);
	}

	stream_write_bit(stream, message->has_voice_relay_update);
	if (message->has_voice_relay_update)
		stream_write_checked(stream, message->voice_relay_index + 1, k_session_count_bits);
}

// Read the host's session settings and return true if the stream has enough data, the settings
// and roster pass their checks and any baseline is older than the update.
// A full update has no baseline. For a partial update, network_session_merge_parameters_update
// checks that the baseline matches the receiver's current version.
// @retail 0xb0900
bool __stdcall message_parameters_update_decode(s_bitstream *stream, long size, s_message_parameters_update *message)
{
	bool valid = true;
	bitstream_read_buffer(stream, message, k_session_id_bits);
	message->update_version = bitstream_read_number(stream, k_long_bits);
	if (bitstream_read_flag(stream))
		message->base_version = NONE;
	else
		message->base_version = bitstream_read_number(stream, k_long_bits);

	// What the session does, who may join it, and its size.
	message->has_mode_update = bitstream_read_flag(stream);
	if (message->has_mode_update)
	{
		message->requires_mode_acknowledgement = bitstream_read_flag(stream);
		message->mode_change_count = bitstream_read_number(stream, k_long_bits);
		message->mode = bitstream_read_number(stream, k_session_mode_bits);
	}
	message->has_language = bitstream_read_flag(stream);
	if (message->has_language)
		message->language = bitstream_read_number(stream, k_language_bits);
	message->has_privacy = bitstream_read_flag(stream);
	if (message->has_privacy)
		message->privacy = bitstream_read_number(stream, k_privacy_bits);
	message->has_listing_update = bitstream_read_flag(stream);
	if (message->has_listing_update)
	{
		message->has_listing_id = bitstream_read_flag(stream);
		if (message->has_listing_id)
			bitstream_read_buffer(stream, message->listing_id, k_session_id_bits);
	}
	message->has_capacity_limits = bitstream_read_flag(stream);
	if (message->has_capacity_limits)
	{
		message->max_member_count = bitstream_read_number(stream, k_session_index_bits) + 1;
		message->max_player_count = bitstream_read_number(stream, k_session_index_bits) + 1;
	}

	// What the party wants to do and how far matchmaking is.
	message->has_party_purpose = bitstream_read_flag(stream);
	if (message->has_party_purpose)
		message->party_purpose = bitstream_read_number(stream, k_party_purpose_bits);
	message->has_end_request_update = bitstream_read_flag(stream);
	if (message->has_end_request_update)
		message->is_end_requested = bitstream_read_flag(stream);
	message->has_hopper_update = bitstream_read_flag(stream);
	if (message->has_hopper_update)
		message->hopper_index = bitstream_read_number(stream, k_hopper_index_bits) - 1;
	message->has_stop_request_update = bitstream_read_flag(stream);
	if (message->has_stop_request_update)
		message->is_matchmaking_stop_requested = bitstream_read_flag(stream);
	message->has_matchmaking_progress = bitstream_read_flag(stream);
	if (message->has_matchmaking_progress)
	{
		message->progress_kind = bitstream_read_number(stream, k_matchmaking_progress_bits);
		if (message->progress_kind == _matchmaking_progress_searching)
		{
			message->search_step = bitstream_read_number(stream, k_search_step_bits);
			message->maximum_search_step = bitstream_read_number(stream, k_search_step_bits);
			message->valid_result_count = bitstream_read_number(stream, k_search_result_count_bits);
			message->public_player_count = bitstream_read_number(stream, k_search_player_count_bits);
		}
		else if (message->progress_kind == _matchmaking_progress_gathering)
			message->remaining_gather_time = bitstream_read_number(stream, k_progress_time_bits);
		else if (message->progress_kind == _matchmaking_progress_waiting_to_start)
			message->remaining_start_time = bitstream_read_number(stream, k_progress_time_bits);
	}
	message->has_lobby_status_update = bitstream_read_flag(stream);
	if (message->has_lobby_status_update)
		message->lobby_status_code = bitstream_read_number(stream, k_lobby_status_bits);
	// The summary includes players with reserved places.
	message->has_summary_update = bitstream_read_flag(stream);
	if (message->has_summary_update)
	{
		message->has_roster_summary = bitstream_read_flag(stream);
		if (message->has_roster_summary)
			valid = session_summary_decode(stream, (s_session_summary *)message->roster_summary);
	}
	message->has_round_update = bitstream_read_flag(stream);
	if (message->has_round_update)
	{
		message->has_round_id = bitstream_read_flag(stream);
		if (message->has_round_id)
			bitstream_read_buffer(stream, message->round_id, k_session_id_bits);
	}

	// The game to play: its map, game ID, random seed, kind of simulation, rules, name and roster.
	message->has_map_update = bitstream_read_flag(stream);
	if (message->has_map_update)
	{
		message->campaign_id = bitstream_read_number(stream, k_long_bits);
		message->map_id = bitstream_read_number(stream, k_long_bits);
		read_byte_string(stream, message->scenario_path, sizeof(message->scenario_path));
	}
	message->has_game_id = bitstream_read_flag(stream);
	if (message->has_game_id)
		bitstream_read_buffer(stream, message->game_id, k_session_id_bits);
	message->has_initial_random_state = bitstream_read_flag(stream);
	if (message->has_initial_random_state)
		message->initial_random_state = bitstream_read_number(stream, k_long_bits);
	message->has_simulation_kind = bitstream_read_flag(stream);
	if (message->has_simulation_kind)
		message->simulation_kind = bitstream_read_number(stream, k_simulation_kind_bits);
	message->has_multiplayer_rules = bitstream_read_flag(stream);
	if (message->has_multiplayer_rules)
		valid = valid && game_variant_decode(stream, message->multiplayer_rules);
	message->has_name = bitstream_read_flag(stream);
	if (message->has_name)
		bitstream_read_wide_string(stream, message->replicated_name, (long)NUMBEROF(message->replicated_name));
	message->has_roster_update = bitstream_read_flag(stream);
	if (message->has_roster_update)
	{
		message->has_game_roster = bitstream_read_flag(stream);
		if (message->has_game_roster)
		{
			// Each machine of the game is listed once.
			message->game_machine_mask = bitstream_read_number(stream, k_session_mask_bits);
			for (long address_index = 0; address_index < MAXIMUM_PLAYERS_PER_SESSION; address_index++)
			{
				if (message->game_machine_mask & (1 << address_index))
				{
					long j;
					bitstream_read_buffer(stream, message->addresses[address_index], k_machine_address_bits);
					for (j = 0; j < address_index; j++)
					{
						if ((message->game_machine_mask & (1 << j)) &&
							memcmp(message->addresses[address_index], message->addresses[j], sizeof(s_machine_address)) == 0)
							valid = false;
					}
				}
			}
			// Player IDs stay unique even after departure. Active players need a listed
			// machine and distinct local slots and controllers on that machine.
			for (long entry_index = 0; entry_index < MAXIMUM_PLAYERS_PER_SESSION; entry_index++)
			{
				message->game_players[entry_index].is_present = stream_read_bit(stream);
				if (message->game_players[entry_index].is_present)
				{
					message->game_players[entry_index].has_left = stream_read_bit(stream);
					if (message->game_players[entry_index].has_left)
					{
						message->game_players[entry_index].local_user_index = NONE;
						message->game_players[entry_index].controller_index = NONE;
					}
					else
					{
						bitstream_read_buffer(stream, message->game_players[entry_index].address, k_machine_address_bits);
						message->game_players[entry_index].local_user_index = (word)bitstream_read_number(stream, k_machine_player_slot_bits);
						message->game_players[entry_index].controller_index = bitstream_read_number(stream, k_controller_index_bits);
					}
					bitstream_read_buffer(stream, message->game_players[entry_index].user_identity, k_user_id_bits);
					byte entry_valid = player_properties_decode(stream, message->game_players[entry_index].player_properties);
					valid = valid && entry_valid;
					if (valid)
					{
						long j;
						if (!message->game_players[entry_index].has_left)
						{
							long found = NONE;
							for (j = 0; j < MAXIMUM_PLAYERS_PER_SESSION; j++)
							{
								if ((message->game_machine_mask & (1 << j)) &&
									memcmp(message->addresses[j], message->game_players[entry_index].address, sizeof(s_machine_address)) == 0)
									found = j;
							}
							valid = found != NONE;
						}
						// A departing player frees the controller but keeps the ID.
						for (j = 0; j < entry_index; j++)
						{
							if (message->game_players[j].is_present)
							{
								valid = valid && memcmp(message->game_players[entry_index].user_identity, message->game_players[j].user_identity, sizeof(XUID)) != 0;
								if (!message->game_players[entry_index].has_left)
								{
									if (memcmp(message->game_players[entry_index].address, message->game_players[j].address, sizeof(s_machine_address)) == 0)
										valid = valid && message->game_players[entry_index].local_user_index != message->game_players[j].local_user_index &&
											message->game_players[entry_index].controller_index != message->game_players[j].controller_index;
								}
							}
						}
					}
				}
			}
		}
	}
	// What the leader does, the countdown, where the party goes next, and the voice relay.
	message->has_editing_status = stream_read_bit(stream);
	if (message->has_editing_status)
		message->leader_is_editing = stream_read_bit(stream);
	message->has_difficulty_update = stream_read_bit(stream);
	if (message->has_difficulty_update)
	{
		message->selected_difficulty = (short)(bitstream_read_number(stream, k_difficulty_bits) - 1);
		if (valid && (message->selected_difficulty == NONE ||
			(message->selected_difficulty >= 0 && message->selected_difficulty < k_game_difficulty_count)))
			valid = true;
		else
			valid = false;
	}
	// The delay records how many seconds remained at its start.
	message->has_countdown_update = stream_read_bit(stream);
	if (message->has_countdown_update)
	{
		message->is_countdown_active = stream_read_bit(stream);
		message->countdown_time = bitstream_read_number(stream, k_countdown_seconds_bits);
		message->countdown_mode = bitstream_read_number(stream, k_countdown_delay_bits);
		if (message->countdown_mode == _countdown_delay_by_player || message->countdown_mode == _countdown_delay_by_machines)
			message->countdown_time_at_delay = bitstream_read_number(stream, k_countdown_seconds_bits);
		else
			message->countdown_time_at_delay = NONE;
		if (message->countdown_mode == _countdown_delay_by_player)
			bitstream_read_buffer(stream, message->delaying_player_id, k_user_id_bits);
	}
	message->has_destination_update = stream_read_bit(stream);
	if (message->has_destination_update)
	{
		message->has_join_destination = stream_read_bit(stream);
		if (message->has_join_destination)
		{
			bool decoded = session_destination_decode(stream, &message->join_destination);
			valid = valid && decoded;
		}
	}
	message->has_voice_relay_update = stream_read_bit(stream);
	if (message->has_voice_relay_update)
		message->voice_relay_index = bitstream_read_number(stream, k_session_count_bits) - 1;

	// The settings are read. Check the update version and the ranges of the settings below.
	valid = valid && !stream_overflowed(stream) &&
		(message->base_version == NONE || message->base_version < message->update_version);
	if (message->has_mode_update)
		valid = valid && message->mode > _network_session_mode_none &&
			message->mode < k_network_session_mode_count && message->mode_change_count >= 0;
	if (message->has_language)
		valid = valid && message->language >= 0 && message->language < k_language_count;
	if (message->has_privacy)
		valid = valid && message->privacy >= 0 && message->privacy < k_network_session_privacy_count;
	if (message->has_capacity_limits)
		valid = valid && message->max_member_count > 0 && message->max_member_count <= MAXIMUM_PLAYERS_PER_SESSION &&
			message->max_player_count > 0 && message->max_player_count <= MAXIMUM_PLAYERS_PER_SESSION;
	if (message->has_party_purpose)
		valid = valid && message->party_purpose >= 0 && message->party_purpose < k_party_purpose_count;
	if (message->has_hopper_update)
		valid = valid && (message->hopper_index == NONE || (message->hopper_index >= 0 && message->hopper_index < k_matchmaking_hopper_count));
	if (message->has_matchmaking_progress)
	{
		valid = valid && message->progress_kind >= 0 && message->progress_kind < k_matchmaking_progress_count;
		if (message->progress_kind == _matchmaking_progress_searching)
			valid = valid &&
				message->search_step >= 0 && message->search_step <= (1 << k_search_step_bits) - 1 &&
				message->maximum_search_step >= 0 && message->maximum_search_step <= (1 << k_search_step_bits) - 1 &&
				message->valid_result_count >= 0 && message->valid_result_count <= (1 << k_search_result_count_bits) - 1 &&
				message->public_player_count >= 0 && message->public_player_count <= (1 << k_search_player_count_bits) - 1;
	}
	if (message->has_lobby_status_update)
		valid = valid && message->lobby_status_code >= 0 && message->lobby_status_code < k_matchmaking_status_count;
	if (message->has_simulation_kind)
		valid = valid && message->simulation_kind >= 0 && message->simulation_kind < k_session_simulation_kind_count;
	if (message->has_countdown_update)
	{
		valid = valid && message->countdown_time >= 0 && message->countdown_mode >= 0 && message->countdown_mode < k_countdown_delay_count;
		if (message->countdown_mode == _countdown_delay_by_player || message->countdown_mode == _countdown_delay_by_machines)
			valid = valid && message->countdown_time_at_delay >= 0;
		else
			valid = valid && message->countdown_time_at_delay == NONE;
	}
	if (message->has_voice_relay_update)
		valid = valid && (PIN(message->voice_relay_index, 0, MAXIMUM_PLAYERS_PER_SESSION - 1) == message->voice_relay_index ||
			message->voice_relay_index == NONE);
	return valid;
}

// Writes the changes to the session settings that a peer asks of the host.
// The summary and destination each have two flags. The first requests a change, and the second
// distinguishes a replacement from a request to clear the old value.
// @retail 0xb14a0
void __stdcall message_parameters_request_encode(s_bitstream *stream, long size, s_network_message_parameters_request *message)
{
	bitstream_write_buffer(stream, message, k_session_id_bits);

	// What the session does, who may join it, and matchmaking.
	stream_write_bit(stream, message->change_mode);
	if (message->change_mode)
		stream_write_checked(stream, message->mode, k_session_mode_bits);
	stream_write_bit(stream, message->change_language);
	if (message->change_language)
		stream_write_checked(stream, message->language, k_language_bits);
	stream_write_bit(stream, message->change_privacy);
	if (message->change_privacy)
		stream_write_checked(stream, message->privacy, k_privacy_bits);
	stream_write_bit(stream, message->change_party_purpose);
	if (message->change_party_purpose)
		stream_write_checked(stream, message->party_purpose, k_party_purpose_bits);
	stream_write_bit(stream, message->change_end_request);
	if (message->change_end_request)
		stream_write_bit(stream, message->game_end_requested);
	stream_write_bit(stream, message->change_hopper);
	if (message->change_hopper)
		stream_write_checked(stream, message->hopper_index + 1, k_hopper_index_bits);
	stream_write_bit(stream, message->change_stop_request);
	if (message->change_stop_request)
		stream_write_bit(stream, message->matchmaking_stop_requested);
	stream_write_bit(stream, message->change_lobby_status);
	if (message->change_lobby_status)
		stream_write_checked(stream, message->lobby_status, k_lobby_status_bits);

	// The parties and players for matchmaking, then the game to play: its map, kind of simulation, rules and name.
	stream_write_bit(stream, message->change_summary);
	if (message->change_summary)
	{
		stream_write_bit(stream, message->has_summary);
		if (message->has_summary)
			session_summary_encode((s_session_summary *)message->summary, stream);
	}
	stream_write_bit(stream, message->change_map);
	if (message->change_map)
	{
		bitstream_write_number(stream, message->campaign_id, k_long_bits);
		bitstream_write_number(stream, message->map_id, k_long_bits);
		for (long i = 0; i < (long)NUMBEROF(message->scenario_path); i++)
		{
			byte character = message->scenario_path[i];
			bitstream_write_number(stream, character, k_character_bits);
			if (character == 0)
				break;
		}
	}
	stream_write_bit(stream, message->change_simulation_kind);
	if (message->change_simulation_kind)
		stream_write_checked(stream, message->simulation_kind, k_simulation_kind_bits);
	stream_write_bit(stream, message->change_game_variant);
	if (message->change_game_variant)
		game_variant_encode(stream, message->multiplayer_rules);
	stream_write_bit(stream, message->change_name);
	if (message->change_name)
	{
		for (long i = 0; i < (long)NUMBEROF(message->name_words); i++)
		{
			word character = message->name_words[i];
			bitstream_write_number(stream, character, k_stream_word_bits);
			if (character == 0)
				break;
		}
	}

	// What the leader does, and where the party goes next.
	stream_write_bit(stream, message->change_editing_status);
	if (message->change_editing_status)
		stream_write_bit(stream, message->leader_is_editing_flag);
	stream_write_bit(stream, message->change_difficulty);
	if (message->change_difficulty)
		stream_write_checked(stream, message->difficulty + 1, k_difficulty_bits);
	stream_write_bit(stream, message->change_destination);
	if (message->change_destination)
	{
		stream_write_bit(stream, message->has_destination);
		if (message->has_destination)
			session_destination_encode(&message->destination, stream);
	}
}

// Read the changes a peer requests and return true if the stream is complete and the requested settings pass all
// checks. These include the checks on the summary, game variant and destination when present. The request uses zero on
// the wire for an unset playlist or difficulty. The decoder accepts playlist indices 0 through 15 and difficulty levels
// 0 through 3 in addition to NONE.
// @retail 0xb1c80
bool __stdcall message_parameters_request_decode(s_bitstream *stream, long size, s_network_message_parameters_request *message)
{
	bool valid = true;

	bitstream_read_buffer(stream, message, k_session_id_bits);

	// What the session does, who may join it, and matchmaking.
	message->change_mode = bitstream_read_flag(stream);
	if (message->change_mode)
		message->mode = bitstream_read_number(stream, k_session_mode_bits);
	message->change_language = bitstream_read_flag(stream);
	if (message->change_language)
		message->language = bitstream_read_number(stream, k_language_bits);
	message->change_privacy = bitstream_read_flag(stream);
	if (message->change_privacy)
		message->privacy = bitstream_read_number(stream, k_privacy_bits);
	message->change_party_purpose = bitstream_read_flag(stream);
	if (message->change_party_purpose)
		message->party_purpose = bitstream_read_number(stream, k_party_purpose_bits);
	message->change_end_request = bitstream_read_flag(stream);
	if (message->change_end_request)
		message->game_end_requested = bitstream_read_flag(stream);
	message->change_hopper = bitstream_read_flag(stream);
	if (message->change_hopper)
		message->hopper_index = bitstream_read_number(stream, k_hopper_index_bits) - 1;
	message->change_stop_request = bitstream_read_flag(stream);
	if (message->change_stop_request)
		message->matchmaking_stop_requested = bitstream_read_flag(stream);
	message->change_lobby_status = bitstream_read_flag(stream);
	if (message->change_lobby_status)
		message->lobby_status = bitstream_read_number(stream, k_lobby_status_bits);

	// The parties and players for matchmaking, then the game to play: its map, kind of simulation, rules and name.
	message->change_summary = bitstream_read_flag(stream);
	if (message->change_summary)
	{
		message->has_summary = bitstream_read_flag(stream);
		if (message->has_summary)
		{
			byte const &decoded = session_summary_decode(stream, (s_session_summary *)message->summary);
			valid = decoded != 0;
		}
	}
	message->change_map = bitstream_read_flag(stream);
	if (message->change_map)
	{
		message->campaign_id = bitstream_read_number(stream, k_long_bits);
		message->map_id = bitstream_read_number(stream, k_long_bits);
		read_byte_string(stream, (byte *)message->scenario_path, sizeof(message->scenario_path));
	}
	message->change_simulation_kind = bitstream_read_flag(stream);
	if (message->change_simulation_kind)
		message->simulation_kind = bitstream_read_number(stream, k_simulation_kind_bits);
	message->change_game_variant = bitstream_read_flag(stream);
	if (message->change_game_variant)
		valid = valid && game_variant_decode(stream, message->multiplayer_rules);
	message->change_name = bitstream_read_flag(stream);
	if (message->change_name)
		bitstream_read_wide_string(stream, message->name_words, (long)NUMBEROF(message->name_words));

	// What the leader does, and where the party goes next.
	message->change_editing_status = bitstream_read_flag(stream);
	if (message->change_editing_status)
		message->leader_is_editing_flag = bitstream_read_flag(stream);
	message->change_difficulty = bitstream_read_flag(stream);
	if (message->change_difficulty)
	{
		message->difficulty = (short)(bitstream_read_number(stream, k_difficulty_bits) - 1);
		valid = valid && (message->difficulty == NONE ||
			(message->difficulty >= 0 && message->difficulty < k_game_difficulty_count));
	}
	message->change_destination = bitstream_read_flag(stream);
	if (message->change_destination)
	{
		message->has_destination = bitstream_read_flag(stream);
		if (message->has_destination)
		{
			bool decoded = session_destination_decode(stream, &message->destination);
			valid = valid && decoded;
		}
	}

	// The request is read. Check the ranges of the settings below.
	bool result = valid && !stream_overflowed(stream);
	if (message->change_mode)
		result = result && message->mode > _network_session_mode_none && message->mode < k_network_session_mode_count;
	if (message->change_language)
		result = result && message->language >= 0 && message->language < k_language_count;
	if (message->change_privacy)
		result = result && message->privacy >= 0 && message->privacy < k_network_session_privacy_count;
	if (message->change_party_purpose)
		result = result && message->party_purpose >= 0 && message->party_purpose < k_party_purpose_count;
	if (message->change_hopper)
		result = result && (message->hopper_index == NONE ||
			(message->hopper_index >= 0 && message->hopper_index < k_matchmaking_hopper_count));
	if (message->change_lobby_status)
		result = result && message->lobby_status >= 0 && message->lobby_status < k_matchmaking_status_count;
	if (message->change_simulation_kind)
		result = result && message->simulation_kind >= 0 && message->simulation_kind < k_session_simulation_kind_count;
	return result;
}

// Writes a peer's request to start, stop or delay the countdown to the game: the flag that starts or stops it,
// the seconds remaining and the reason for a delay. Only a delay by a player includes the player's ID.
// @retail 0xb1fd0
void __stdcall message_countdown_timer_encode(s_bitstream *stream, long size, s_network_message_countdown_timer *message)
{
	bitstream_write_buffer(stream, message, k_session_id_bits);
	stream_write_bit(stream, message->start);
	stream_write_checked(stream, message->countdown, k_countdown_seconds_bits);
	stream_write_checked(stream, message->countdown_mode, k_countdown_delay_bits);
	if (message->countdown_mode == _countdown_delay_by_player)
		bitstream_write_buffer(stream, message->delaying_player_id, k_user_id_bits);
}

// Reads a countdown request and returns true for a complete request with valid seconds and delay mode.
// @retail 0xb20c0
bool __stdcall message_countdown_timer_decode(s_bitstream *stream, long size, s_network_message_countdown_timer *message)
{
	bitstream_read_buffer(stream, message, k_session_id_bits);
	message->start = bitstream_read_flag(stream);
	message->countdown = bitstream_read_number(stream, k_countdown_seconds_bits);
	message->countdown_mode = bitstream_read_number(stream, k_countdown_delay_bits);
	if (message->countdown_mode == _countdown_delay_by_player)
		bitstream_read_buffer(stream, message->delaying_player_id, k_user_id_bits);
	if (!stream_overflowed(stream) && message->countdown >= 0 && message->countdown_mode >= 0 &&
		message->countdown_mode < k_countdown_delay_count)
		return true;
	return false;
}

// Writes a peer's confirmation of the session mode and of the particular change to it that the peer has seen.
// @retail 0xb2140
void __stdcall message_mode_acknowledge_encode(s_bitstream *stream, long size, s_network_message_mode_acknowledge *message)
{
	bitstream_write_buffer(stream, message, k_session_id_bits);
	stream_write_checked(stream, message->mode, k_session_mode_bits);
	bitstream_write_number(stream, message->mode_count, k_long_bits);
}

// Reads a mode acknowledgement and returns true if complete with a valid mode and change count.
// @retail 0xb21b0
bool __stdcall message_mode_acknowledge_decode(s_bitstream *stream, long size, s_network_message_mode_acknowledge *message)
{
	bitstream_read_buffer(stream, message, k_session_id_bits);
	message->mode = bitstream_read_number(stream, k_session_mode_bits);
	message->mode_count = bitstream_read_number(stream, k_long_bits);
	if (!stream_overflowed(stream) && message->mode > _network_session_mode_none &&
		message->mode < k_network_session_mode_count && message->mode_count >= 0)
		return true;
	return false;
}

// Registers the four session settings messages with their sizes, encoders and decoders.
// @retail 0xb2220
void network_message_types_register_session_parameters(c_network_message_type_table *collection)
{
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_parameters_update, "parameters-update", sizeof(s_message_parameters_update),
		message_parameters_update_encode, message_parameters_update_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_parameters_request, "parameters-request", sizeof(s_network_message_parameters_request),
		message_parameters_request_encode, message_parameters_request_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_countdown_timer, "countdown-timer", sizeof(s_network_message_countdown_timer),
		message_countdown_timer_encode, message_countdown_timer_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_mode_acknowledge, "mode-acknowledge", sizeof(s_network_message_mode_acknowledge),
		message_mode_acknowledge_encode, message_mode_acknowledge_decode);
}

// Writes the connection details of the session that the whole party is to join next.
// Requests and updates share this part.
// @retail 0xb2330
void session_destination_encode(s_session_join_destination *destination, s_bitstream *stream)
{
	stream_write_checked(stream, destination->uses_local_addresses, 1);
	bitstream_write_buffer(stream, destination->session_id, k_session_id_bits);
	bitstream_write_buffer(stream, destination->session_key, k_session_key_bits);
	bitstream_write_buffer(stream, destination->host_address, k_member_identity_bits);
	stream_write_checked(stream, destination->network_type, k_network_type_bits);
}

// Read the target session's connection details and return true if the local address flag
// and network mode are in range. The enclosing message checks for stream overflow.
// @retail 0xb23d0
bool session_destination_decode(s_bitstream *stream, s_session_join_destination *destination)
{
	destination->uses_local_addresses = bitstream_read_number(stream, 1);
	bitstream_read_buffer(stream, destination->session_id, k_session_id_bits);
	bitstream_read_buffer(stream, destination->session_key, k_session_key_bits);
	bitstream_read_buffer(stream, destination->host_address, k_member_identity_bits);
	destination->network_type = bitstream_read_number(stream, k_network_type_bits);
	if (destination->uses_local_addresses >= 0 && destination->uses_local_addresses < 2 &&
		destination->network_type >= 0 && destination->network_type < k_network_session_type_count)
		return true;
	return false;
}
