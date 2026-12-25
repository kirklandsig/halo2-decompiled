// @flags /O2 /Gr
/* Peers request changes to session settings, and the host sends the resulting settings back.
   These message formats also carry the start countdown and acknowledgements of mode changes. */

#include "base_definitions.h"
#include "bitstream.h"
#include "bitstream_vectors.h"
#include "network_message_types.h"
#include "network_session_records.h"
#include <string.h>
#include "network_session_codecs.h"

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

#include "session_parameters_update.h"

// A full update uses NONE for the baseline. For a change, the host sets a bit for each group
// that differs from the baseline. A second bit lets the host clear a summary, roster or destination.
// @retail 0x000af890
void __stdcall message_parameters_update_encode(s_bitstream *stream, long size, s_message_parameters_update *message)
{
	long i;

	bitstream_write_buffer(stream, message->header.data, 64);
	bitstream_write_number(stream, message->update_count, 32);
	if (message->baseline_update_count == NONE)
	{
		stream_write_bit(stream, true);
	}
	else
	{
		stream_write_bit(stream, false);
		bitstream_write_number(stream, message->baseline_update_count, 32);
	}

	stream_write_bit(stream, message->has_mode_update);
	if (message->has_mode_update)
	{
		stream_write_bit(stream, message->requires_mode_acknowledgement);
		bitstream_write_number(stream, message->mode_change_count, 32);
		stream_write_checked(stream, message->session_mode, 5);
	}

	stream_write_bit(stream, message->has_language);
	if (message->has_language)
	{
		stream_write_checked(stream, message->language, 4);
	}

	stream_write_bit(stream, message->has_privacy);
	if (message->has_privacy)
	{
		stream_write_checked(stream, message->privacy, 2);
	}

	stream_write_bit(stream, message->has_listing_update);
	if (message->has_listing_update)
	{
		stream_write_bit(stream, message->has_listing_id);
		if (message->has_listing_id)
			bitstream_write_buffer(stream, message->listing_id, 64);
	}

	// Four bits cover machine and player limits of 1 through 16 by storing each limit minus one.
	stream_write_bit(stream, message->has_capacity_limits);
	if (message->has_capacity_limits)
	{
		stream_write_checked(stream, message->maximum_member_count - 1, 4);
		stream_write_checked(stream, message->player_capacity - 1, 4);
	}

	stream_write_bit(stream, message->has_lobby_mode);
	if (message->has_lobby_mode)
		stream_write_checked(stream, message->lobby_mode, 2);

	stream_write_bit(stream, message->has_end_request_update);
	if (message->has_end_request_update)
		stream_write_bit(stream, message->game_end_requested);

	stream_write_bit(stream, message->has_hopper_update);
	if (message->has_hopper_update)
		stream_write_checked(stream, message->hopper_index + 1, 5);

	stream_write_bit(stream, message->has_stop_request_update);
	if (message->has_stop_request_update)
		stream_write_bit(stream, message->matchmaking_stop_requested);

	stream_write_bit(stream, message->has_matchmaking_progress);
	if (message->has_matchmaking_progress)
	{
		stream_write_checked(stream, message->progress_kind, 3);
		dword kind = message->progress_kind;
		if (kind == 1)
		{
			stream_write_checked(stream, message->search_step, 4);
			stream_write_checked(stream, message->search_step_limit, 4);
			stream_write_checked(stream, message->search_result_count, 6);
			stream_write_checked(stream, message->filled_public_slot_count, 10);
		}
		if (kind == 2)
			stream_write_checked(stream, message->gathering_time, 10);
		if (kind == 3)
			stream_write_checked(stream, message->start_delay_time, 10);
	}

	stream_write_bit(stream, message->has_matchmaking_result);
	if (message->has_matchmaking_result)
		stream_write_checked(stream, message->lobby_status, 5);

	// The summary precedes the round identifier in the stream.
	stream_write_bit(stream, message->has_summary_update);
	if (message->has_summary_update)
	{
		stream_write_bit(stream, message->has_summary);
		if (message->has_summary)
			session_summary_encode(message->session_summary, stream);
	}

	stream_write_bit(stream, message->has_round_update);
	if (message->has_round_update)
	{
		stream_write_bit(stream, message->has_round_id);
		if (message->has_round_id)
			bitstream_write_buffer(stream, message->round_id, 64);
	}

	stream_write_bit(stream, message->has_map_update);
	if (message->has_map_update)
	{
		bitstream_write_number(stream, message->campaign_id, 32);
		bitstream_write_number(stream, message->map_id, 32);
		i = 0;
		do
		{
			byte character = message->scenario_path[i];
			bitstream_write_number(stream, character, 8);
			if (!character)
				break;
			i++;
		} while (i < 128);
	}

	stream_write_bit(stream, message->has_game_id);
	if (message->has_game_id)
		bitstream_write_buffer(stream, message->game_id, 64);

	stream_write_bit(stream, message->has_random_seed);
	if (message->has_random_seed)
		bitstream_write_number(stream, message->initial_random_seed, 32);

	stream_write_bit(stream, message->has_simulation_kind);
	if (message->has_simulation_kind)
		stream_write_checked(stream, message->simulation_kind, 2);

	stream_write_bit(stream, message->has_game_variant);
	if (message->has_game_variant)
		game_variant_encode(stream, message->game_variant);

	stream_write_bit(stream, message->has_name);
	if (message->has_name)
	{
		for (i = 0; i < 32; i++)
		{
			word value = message->replicated_name[i];
			bitstream_write_number(stream, value, 16);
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
			stream_write_checked(stream, message->game_machine_mask, 16);
			for (i = 0; i < 16; i++)
			{
				if (message->game_machine_mask & (1 << i))
					bitstream_write_buffer(stream, message->addresses[i], 48);
			}

			for (i = 0; i < 16; i++)
			{
				s_message_parameters_update_player *entry = &message->entries[i];
				stream_write_bit(stream, entry->is_present);
				if (entry->is_present)
				{
					stream_write_bit(stream, entry->has_left);
					if (!entry->has_left)
					{
						bitstream_write_buffer(stream, entry->address, 48);
						stream_write_checked(stream, entry->local_user_index, 2);
						stream_write_checked(stream, entry->controller_index, 2);
					}
					bitstream_write_buffer(stream, entry->user_identity, 96);
					player_properties_encode(stream, entry->player_properties);
				}
			}
		}
	}

	stream_write_bit(stream, message->has_editing_status);
	if (message->has_editing_status)
		stream_write_bit(stream, message->leader_is_editing);

	stream_write_bit(stream, message->has_difficulty_update);
	if (message->has_difficulty_update)
		stream_write_checked(stream, message->difficulty_index + 1, 3);

	stream_write_bit(stream, message->has_countdown_update);
	if (message->has_countdown_update)
	{
		stream_write_bit(stream, message->countdown_active);
		stream_write_checked(stream, message->countdown_seconds, 12);
		stream_write_checked(stream, message->countdown_mode, 2);
		if (message->countdown_mode == 1 || message->countdown_mode == 2)
			stream_write_checked(stream, message->countdown_delay_time, 12);
		if (message->countdown_mode == 1)
			bitstream_write_buffer(stream, message->delaying_player_id, 96);
	}

	stream_write_bit(stream, message->has_destination_update);
	if (message->has_destination_update)
	{
		stream_write_bit(stream, message->has_destination);
		if (message->has_destination)
			session_destination_encode(&message->destination, stream);
	}

	stream_write_bit(stream, message->has_voice_relay_update);
	if (message->has_voice_relay_update)
		stream_write_checked(stream, message->voice_relay_member_index + 1, 5);
}

// The decoder checks the settings and roster and requires the update to follow its baseline.
// network_session_merge_parameters_update checks the baseline against the receiver's current version.
// @retail 0xb0900
bool __stdcall message_parameters_update_decode(s_bitstream *stream, long unused, s_message_parameters_update *message)
{
	bool valid = true;
	bitstream_read_buffer(stream, message, 0x40);
	message->update_count = bitstream_read_number(stream, 0x20);
	if (bitstream_read_flag(stream))
		message->baseline_update_count = NONE;
	else
		message->baseline_update_count = bitstream_read_number(stream, 0x20);
	message->has_mode_update = bitstream_read_flag(stream);
	if (message->has_mode_update)
	{
		message->requires_mode_acknowledgement = bitstream_read_flag(stream);
		message->mode_change_count = bitstream_read_number(stream, 0x20);
		message->session_mode = bitstream_read_number(stream, 5);
	}
	message->has_language = bitstream_read_flag(stream);
	if (message->has_language)
		message->language = bitstream_read_number(stream, 4);
	message->has_privacy = bitstream_read_flag(stream);
	if (message->has_privacy)
		message->privacy = bitstream_read_number(stream, 2);
	message->has_listing_update = bitstream_read_flag(stream);
	if (message->has_listing_update)
	{
		message->has_listing_id = bitstream_read_flag(stream);
		if (message->has_listing_id)
			bitstream_read_buffer(stream, message->listing_id, 0x40);
	}
	message->has_capacity_limits = bitstream_read_flag(stream);
	if (message->has_capacity_limits)
	{
		message->maximum_member_count = bitstream_read_number(stream, 4) + 1;
		message->player_capacity = bitstream_read_number(stream, 4) + 1;
	}
	message->has_lobby_mode = bitstream_read_flag(stream);
	if (message->has_lobby_mode)
		message->lobby_mode = bitstream_read_number(stream, 2);
	message->has_end_request_update = bitstream_read_flag(stream);
	if (message->has_end_request_update)
		message->game_end_requested = bitstream_read_flag(stream);
	message->has_hopper_update = bitstream_read_flag(stream);
	if (message->has_hopper_update)
		message->hopper_index = bitstream_read_number(stream, 5) - 1;
	message->has_stop_request_update = bitstream_read_flag(stream);
	if (message->has_stop_request_update)
		message->matchmaking_stop_requested = bitstream_read_flag(stream);
	message->has_matchmaking_progress = bitstream_read_flag(stream);
	if (message->has_matchmaking_progress)
	{
		message->progress_kind = bitstream_read_number(stream, 3);
		if (message->progress_kind == 1)
		{
			message->search_step = bitstream_read_number(stream, 4);
			message->search_step_limit = bitstream_read_number(stream, 4);
			message->search_result_count = bitstream_read_number(stream, 6);
			message->filled_public_slot_count = bitstream_read_number(stream, 10);
		}
		else if (message->progress_kind == 2)
			message->gathering_time = bitstream_read_number(stream, 10);
		else if (message->progress_kind == 3)
			message->start_delay_time = bitstream_read_number(stream, 10);
	}
	message->has_matchmaking_result = bitstream_read_flag(stream);
	if (message->has_matchmaking_result)
		message->lobby_status = bitstream_read_number(stream, 5);
	message->has_summary_update = bitstream_read_flag(stream);
	if (message->has_summary_update)
	{
		message->has_summary = bitstream_read_flag(stream);
		if (message->has_summary)
			valid = session_summary_decode(stream, message->session_summary);
	}
	message->has_round_update = bitstream_read_flag(stream);
	if (message->has_round_update)
	{
		message->has_round_id = bitstream_read_flag(stream);
		if (message->has_round_id)
			bitstream_read_buffer(stream, message->round_id, 0x40);
	}
	message->has_map_update = bitstream_read_flag(stream);
	if (message->has_map_update)
	{
		message->campaign_id = bitstream_read_number(stream, 0x20);
		message->map_id = bitstream_read_number(stream, 0x20);
		read_byte_string(stream, message->scenario_path, 0x80);
	}
	message->has_game_id = bitstream_read_flag(stream);
	if (message->has_game_id)
		bitstream_read_buffer(stream, message->game_id, 0x40);
	message->has_random_seed = bitstream_read_flag(stream);
	if (message->has_random_seed)
		message->initial_random_seed = bitstream_read_number(stream, 0x20);
	message->has_simulation_kind = bitstream_read_flag(stream);
	if (message->has_simulation_kind)
		message->simulation_kind = bitstream_read_number(stream, 2);
	message->has_game_variant = bitstream_read_flag(stream);
	if (message->has_game_variant)
		valid = valid && game_variant_decode(stream, message->game_variant);
	message->has_name = bitstream_read_flag(stream);
	if (message->has_name)
		bitstream_read_wide_string(stream, message->replicated_name, 0x20);
	message->has_roster_update = bitstream_read_flag(stream);
	if (message->has_roster_update)
	{
		message->has_game_roster = bitstream_read_flag(stream);
		if (message->has_game_roster)
		{
			message->game_machine_mask = bitstream_read_number(stream, 0x10);
			for (long address_index = 0; address_index < 16; address_index++)
			{
				if (message->game_machine_mask & (1 << address_index))
				{
					long j;
					bitstream_read_buffer(stream, message->addresses[address_index], 0x30);
					for (j = 0; j < address_index; j++)
					{
						if ((message->game_machine_mask & (1 << j)) && memcmp(message->addresses[address_index], message->addresses[j], 6) == 0)
							valid = false;
					}
				}
			}
			// Player IDs stay unique even after departure. Active players need a listed
			// machine and distinct local slots and controllers on that machine.
			for (long entry_index = 0; entry_index < 16; entry_index++)
			{
				message->entries[entry_index].is_present = stream_read_bit(stream);
				if (message->entries[entry_index].is_present)
				{
					message->entries[entry_index].has_left = stream_read_bit(stream);
					if (message->entries[entry_index].has_left)
					{
						message->entries[entry_index].local_user_index = NONE;
						message->entries[entry_index].controller_index = NONE;
					}
					else
					{
						bitstream_read_buffer(stream, message->entries[entry_index].address, 0x30);
						message->entries[entry_index].local_user_index = (word)bitstream_read_number(stream, 2);
						message->entries[entry_index].controller_index = bitstream_read_number(stream, 2);
					}
					bitstream_read_buffer(stream, message->entries[entry_index].user_identity, 0x60);
					byte entry_valid = player_properties_decode(stream, message->entries[entry_index].player_properties);
					valid = valid && entry_valid;
					if (valid)
					{
						long j;
						if (!message->entries[entry_index].has_left)
						{
							long found = NONE;
							for (j = 0; j < 16; j++)
							{
								if ((message->game_machine_mask & (1 << j)) && memcmp(message->addresses[j], message->entries[entry_index].address, 6) == 0)
									found = j;
							}
							valid = found != NONE;
						}
						for (j = 0; j < entry_index; j++)
						{
							if (message->entries[j].is_present)
							{
								valid = valid && memcmp(message->entries[entry_index].user_identity, message->entries[j].user_identity, 12) != 0;
								if (!message->entries[entry_index].has_left)
								{
									if (memcmp(message->entries[entry_index].address, message->entries[j].address, 6) == 0)
										valid = valid && message->entries[entry_index].local_user_index != message->entries[j].local_user_index && message->entries[entry_index].controller_index != message->entries[j].controller_index;
								}
							}
						}
					}
				}
			}
		}
	}
	message->has_editing_status = stream_read_bit(stream);
	if (message->has_editing_status)
		message->leader_is_editing = stream_read_bit(stream);
	message->has_difficulty_update = stream_read_bit(stream);
	if (message->has_difficulty_update)
	{
		message->difficulty_index = (short)(bitstream_read_number(stream, 3) - 1);
		if (valid && (message->difficulty_index == NONE || (message->difficulty_index >= 0 && message->difficulty_index < 4)))
			valid = true;
		else
			valid = false;
	}
	message->has_countdown_update = stream_read_bit(stream);
	if (message->has_countdown_update)
	{
		message->countdown_active = stream_read_bit(stream);
		message->countdown_seconds = bitstream_read_number(stream, 12);
		message->countdown_mode = bitstream_read_number(stream, 2);
		if (message->countdown_mode == 1 || message->countdown_mode == 2)
			message->countdown_delay_time = bitstream_read_number(stream, 12);
		else
			message->countdown_delay_time = NONE;
		if (message->countdown_mode == 1)
			bitstream_read_buffer(stream, message->delaying_player_id, 0x60);
	}
	message->has_destination_update = stream_read_bit(stream);
	if (message->has_destination_update)
	{
		message->has_destination = stream_read_bit(stream);
		if (message->has_destination)
        {
            bool decoded = session_destination_decode(stream, &message->destination);
            valid = valid && decoded;
        }
	}
	message->has_voice_relay_update = stream_read_bit(stream);
	if (message->has_voice_relay_update)
		message->voice_relay_member_index = bitstream_read_number(stream, 5) - 1;
	valid = valid && !stream_overflowed(stream) && (message->baseline_update_count == NONE || message->baseline_update_count < message->update_count);
	if (message->has_mode_update)
		valid = valid && message->session_mode > 0 && message->session_mode < 19 && message->mode_change_count >= 0;
	if (message->has_language)
		valid = valid && message->language >= 0 && message->language < 9;
	if (message->has_privacy)
		valid = valid && message->privacy >= 0 && message->privacy < 3;
	if (message->has_capacity_limits)
		valid = valid && message->maximum_member_count > 0 && message->maximum_member_count <= 16 && message->player_capacity > 0 && message->player_capacity <= 16;
	if (message->has_lobby_mode)
		valid = valid && message->lobby_mode >= 0 && message->lobby_mode < 3;
	if (message->has_hopper_update)
		valid = valid && (message->hopper_index == NONE || (message->hopper_index >= 0 && message->hopper_index < 16));
	if (message->has_matchmaking_progress)
	{
		valid = valid && message->progress_kind >= 0 && message->progress_kind < 5;
		if (message->progress_kind == 1)
			valid = valid && message->search_step >= 0 && message->search_step <= 15 && message->search_step_limit >= 0 && message->search_step_limit <= 15 && message->search_result_count >= 0 && message->search_result_count <= 63 && message->filled_public_slot_count >= 0 && message->filled_public_slot_count <= 1023;
	}
	if (message->has_matchmaking_result)
		valid = valid && message->lobby_status >= 0 && message->lobby_status < 20;
	if (message->has_simulation_kind)
		valid = valid && message->simulation_kind >= 0 && message->simulation_kind < 3;
	if (message->has_countdown_update)
	{
		valid = valid && message->countdown_seconds >= 0 && message->countdown_mode >= 0 && message->countdown_mode < 3;
		if (message->countdown_mode == 1 || message->countdown_mode == 2)
			valid = valid && message->countdown_delay_time >= 0;
		else
			valid = valid && message->countdown_delay_time == NONE;
	}
	if (message->has_voice_relay_update)
		valid = valid && (PIN(message->voice_relay_member_index, 0, 15) == message->voice_relay_member_index || message->voice_relay_member_index == NONE);
	return valid;
}

/* A peer marks each setting it wants to change in this 0x59c-byte request. The host accepts
   most changes only from the leader, but any member can ask to stop matchmaking. */
struct s_message_parameters_request
{
	s_message_header header;
	bool has_value0;
	long requested_state;
	bool has_value1;
	long language;
	bool has_value2;
	long privacy;
	bool has_value3;
	long lobby_type;
	bool has_flag4;
	bool game_end_requested;
	bool has_value5;
	long playlist_selection;
	bool has_flag6;
	bool matchmaking_stop_requested;
	bool has_value7;
	long lobby_notice;
	bool has_part8;
	bool part8_valid;
	dword part8[0xc2];
	bool has_name;
	dword name_value0;
	dword name_value1;
	byte name[0x80];
	bool has_value10;
	long session_kind;
	bool has_part11;
	dword part11[0x4c];
	bool has_words;
	word words[0x20];
	bool has_flag13;
	bool leader_is_editing;
	bool has_value14;
	short mission_challenge_level;
	bool has_part15;
	bool part15_valid;
	s_session_join_destination part15;
};

// The summary and destination each have two flags. The first requests a change, and the second
// distinguishes a replacement from a request to clear the old value.
// @retail 0xb14a0
void __stdcall message_parameters_request_encode(s_bitstream *stream, long size, void *message_)
{
	s_message_parameters_request *message = (s_message_parameters_request *)message_;

	bitstream_write_buffer(stream, message, 0x40);
	stream_write_bit(stream, message->has_value0);
	if (message->has_value0)
		stream_write_checked(stream, message->requested_state, 5);
	stream_write_bit(stream, message->has_value1);
	if (message->has_value1)
		stream_write_checked(stream, message->language, 4);
	stream_write_bit(stream, message->has_value2);
	if (message->has_value2)
		stream_write_checked(stream, message->privacy, 2);
	stream_write_bit(stream, message->has_value3);
	if (message->has_value3)
		stream_write_checked(stream, message->lobby_type, 2);
	stream_write_bit(stream, message->has_flag4);
	if (message->has_flag4)
		stream_write_bit(stream, message->game_end_requested);
	stream_write_bit(stream, message->has_value5);
	if (message->has_value5)
		stream_write_checked(stream, message->playlist_selection + 1, 5);
	stream_write_bit(stream, message->has_flag6);
	if (message->has_flag6)
		stream_write_bit(stream, message->matchmaking_stop_requested);
	stream_write_bit(stream, message->has_value7);
	if (message->has_value7)
		stream_write_checked(stream, message->lobby_notice, 5);
	stream_write_bit(stream, message->has_part8);
	if (message->has_part8)
	{
		stream_write_bit(stream, message->part8_valid);
		if (message->part8_valid)
			session_summary_encode(message->part8, stream);
	}
	stream_write_bit(stream, message->has_name);
	if (message->has_name)
	{
		bitstream_write_number(stream, message->name_value0, 32);
		bitstream_write_number(stream, message->name_value1, 32);
		for (long i = 0; i < 0x80; i++)
		{
			byte c = message->name[i];
			bitstream_write_number(stream, c, 8);
			if (c == 0)
				break;
		}
	}
	stream_write_bit(stream, message->has_value10);
	if (message->has_value10)
		stream_write_checked(stream, message->session_kind, 2);
	stream_write_bit(stream, message->has_part11);
	if (message->has_part11)
		game_variant_encode(stream, message->part11);
	stream_write_bit(stream, message->has_words);
	if (message->has_words)
	{
		for (long i = 0; i < 0x20; i++)
		{
			word w = message->words[i];
			bitstream_write_number(stream, w, 16);
			if (w == 0)
				break;
		}
	}
	stream_write_bit(stream, message->has_flag13);
	if (message->has_flag13)
		stream_write_bit(stream, message->leader_is_editing);
	stream_write_bit(stream, message->has_value14);
	if (message->has_value14)
		stream_write_checked(stream, message->mission_challenge_level + 1, 3);
	stream_write_bit(stream, message->has_part15);
	if (message->has_part15)
	{
		stream_write_bit(stream, message->part15_valid);
		if (message->part15_valid)
			session_destination_encode(&message->part15, stream);
	}
}

// The request uses zero on the wire for an unset playlist or difficulty. The decoder accepts
// playlist indices 0 through 15 and difficulty levels 0 through 3 in addition to NONE.
// @retail 0xb1c80
bool __stdcall message_parameters_request_decode(s_bitstream *stream, long size, void *message_)
{
	s_message_parameters_request *message = (s_message_parameters_request *)message_;
	bool valid = true;

	bitstream_read_buffer(stream, message, 0x40);
	message->has_value0 = bitstream_read_flag(stream);
	if (message->has_value0)
		message->requested_state = bitstream_read_number(stream, 5);
	message->has_value1 = bitstream_read_flag(stream);
	if (message->has_value1)
		message->language = bitstream_read_number(stream, 4);
	message->has_value2 = bitstream_read_flag(stream);
	if (message->has_value2)
		message->privacy = bitstream_read_number(stream, 2);
	message->has_value3 = bitstream_read_flag(stream);
	if (message->has_value3)
		message->lobby_type = bitstream_read_number(stream, 2);
	message->has_flag4 = bitstream_read_flag(stream);
	if (message->has_flag4)
		message->game_end_requested = bitstream_read_flag(stream);
	message->has_value5 = bitstream_read_flag(stream);
	if (message->has_value5)
		message->playlist_selection = bitstream_read_number(stream, 5) - 1;
	message->has_flag6 = bitstream_read_flag(stream);
	if (message->has_flag6)
		message->matchmaking_stop_requested = bitstream_read_flag(stream);
	message->has_value7 = bitstream_read_flag(stream);
	if (message->has_value7)
		message->lobby_notice = bitstream_read_number(stream, 5);
	message->has_part8 = bitstream_read_flag(stream);
	if (message->has_part8)
	{
		message->part8_valid = bitstream_read_flag(stream);
		if (message->part8_valid)
		{
			byte const &decoded = session_summary_decode(stream, message->part8);
			valid = decoded != 0;
		}
	}
	message->has_name = bitstream_read_flag(stream);
	if (message->has_name)
	{
		message->name_value0 = bitstream_read_number(stream, 32);
		message->name_value1 = bitstream_read_number(stream, 32);
		read_byte_string(stream, message->name, 0x80);
	}
	message->has_value10 = bitstream_read_flag(stream);
	if (message->has_value10)
		message->session_kind = bitstream_read_number(stream, 2);
	message->has_part11 = bitstream_read_flag(stream);
	if (message->has_part11)
		valid = valid && game_variant_decode(stream, message->part11);
	message->has_words = bitstream_read_flag(stream);
	if (message->has_words)
		bitstream_read_wide_string(stream, message->words, 0x20);
	message->has_flag13 = bitstream_read_flag(stream);
	if (message->has_flag13)
		message->leader_is_editing = bitstream_read_flag(stream);
	message->has_value14 = bitstream_read_flag(stream);
	if (message->has_value14)
	{
		message->mission_challenge_level = (short)(bitstream_read_number(stream, 3) - 1);
		valid = valid && (message->mission_challenge_level == -1 || (message->mission_challenge_level >= 0 && message->mission_challenge_level < 4));
	}
	message->has_part15 = bitstream_read_flag(stream);
	if (message->has_part15)
	{
		message->part15_valid = bitstream_read_flag(stream);
		if (message->part15_valid)
		{
			bool decoded = session_destination_decode(stream, &message->part15);
			valid = valid && decoded;
		}
	}
	bool result = valid && !stream_overflowed(stream);
	if (message->has_value0)
		result = result && message->requested_state > 0 && message->requested_state < 0x13;
	if (message->has_value1)
		result = result && message->language >= 0 && message->language < 9;
	if (message->has_value2)
		result = result && message->privacy >= 0 && message->privacy < 3;
	if (message->has_value3)
		result = result && message->lobby_type >= 0 && message->lobby_type < 3;
	if (message->has_value5)
		result = result && (message->playlist_selection == NONE || (message->playlist_selection >= 0 && message->playlist_selection < 0x10));
	if (message->has_value7)
		result = result && message->lobby_notice >= 0 && message->lobby_notice < 0x14;
	if (message->has_value10)
		result = result && message->session_kind >= 0 && message->session_kind < 3;
	return result;
}

/* A peer sends the host this 0x20-byte countdown request. Only the leader can start or stop
   the countdown. Mode 1 identifies the player delaying the start. */
struct s_message_countdown_timer
{
	s_message_header header;
	bool flag;
	long value;
	long kind;
	byte data[0xc];
};

// @retail 0xb1fd0
void __stdcall message_countdown_timer_encode(s_bitstream *stream, long size, void *message_)
{
	s_message_countdown_timer *message = (s_message_countdown_timer *)message_;

	bitstream_write_buffer(stream, message, 0x40);
	stream_write_bit(stream, message->flag);
	stream_write_checked(stream, message->value, 12);
	stream_write_checked(stream, message->kind, 2);
	if (message->kind == 1)
		bitstream_write_buffer(stream, message->data, 0x60);
}

// @retail 0xb20c0
bool __stdcall message_countdown_timer_decode(s_bitstream *stream, long size, void *message_)
{
	s_message_countdown_timer *message = (s_message_countdown_timer *)message_;

	bitstream_read_buffer(stream, message, 0x40);
	message->flag = bitstream_read_flag(stream);
	message->value = bitstream_read_number(stream, 12);
	message->kind = bitstream_read_number(stream, 2);
	if (message->kind == 1)
		bitstream_read_buffer(stream, message->data, 0x60);
	if (!stream_overflowed(stream) && message->value >= 0 && message->kind >= 0 && message->kind < 3)
		return true;
	return false;
}

/* The host matches both the mode and the change count in this 0x10-byte reply.
   A late reply for an earlier change to the same mode cannot satisfy the current request. */
struct s_message_mode_acknowledge
{
	s_message_header header;
	long mode;
	long value;
};

// @retail 0xb2140
void __stdcall message_mode_acknowledge_encode(s_bitstream *stream, long size, void *message_)
{
	s_message_mode_acknowledge *message = (s_message_mode_acknowledge *)message_;

	bitstream_write_buffer(stream, message, 0x40);
	stream_write_checked(stream, message->mode, 5);
	bitstream_write_number(stream, message->value, 32);
}

// @retail 0xb21b0
bool __stdcall message_mode_acknowledge_decode(s_bitstream *stream, long size, void *message_)
{
	s_message_mode_acknowledge *message = (s_message_mode_acknowledge *)message_;

	bitstream_read_buffer(stream, message, 0x40);
	message->mode = bitstream_read_number(stream, 5);
	message->value = bitstream_read_number(stream, 32);
	if (!stream_overflowed(stream) && message->mode > 0 && message->mode < 0x13 && message->value >= 0)
		return true;
	return false;
}

// @retail 0xb2220
void network_message_types_register_session_parameters(c_network_message_type_table *collection)
{
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_parameters_update, "parameters-update", 0x14d8, message_parameters_update_encode, message_parameters_update_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_parameters_request, "parameters-request", 0x59c, message_parameters_request_encode, message_parameters_request_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_countdown_timer, "countdown-timer", 0x20, message_countdown_timer_encode, message_countdown_timer_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_mode_acknowledge, "mode-acknowledge", 0x10, message_mode_acknowledge_encode, message_mode_acknowledge_decode);
}

// Requests and updates share the target session's connection details so the whole party can join it.
// @retail 0xb2330
void session_destination_encode(s_session_join_destination *part, s_bitstream *stream)
{
	stream_write_checked(stream, part->uses_local_key, 1);
	bitstream_write_buffer(stream, part->session_id, 0x40);
	bitstream_write_buffer(stream, part->session_key, 0x80);
	bitstream_write_buffer(stream, part->host_address, 0x120);
	stream_write_checked(stream, part->network_mode, 2);
}

// Only network modes 0 through 2 are valid. The enclosing message checks for stream overflow.
// @retail 0xb23d0
bool session_destination_decode(s_bitstream *stream, s_session_join_destination *part)
{
	part->uses_local_key = bitstream_read_number(stream, 1);
	bitstream_read_buffer(stream, part->session_id, 0x40);
	bitstream_read_buffer(stream, part->session_key, 0x80);
	bitstream_read_buffer(stream, part->host_address, 0x120);
	part->network_mode = bitstream_read_number(stream, 2);
	if (part->uses_local_key >= 0 && part->uses_local_key < 2 && part->network_mode >= 0 && part->network_mode < 3)
		return true;
	return false;
}
