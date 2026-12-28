// @flags /O2 /Gr
/* These messages keep the session roster in sync. Peers report their machine and local players,
   and the host sends membership changes to the session. The leader is the member that chooses what to play.
   It need not be the host. Other messages let it pass leadership to another member or boot a machine.
   Start at network_message_types_register_session_membership, at the end. It pairs each message's encoder,
   which writes the message to a bit stream, with its decoder. A decoder returns false if the stream ends early
   or a value it checks is out of range. */

#include "base_definitions.h"
#include "bitstream.h"
#include "bitstream_vectors.h"
#include "network_message_types.h"
#include "network_session_codecs.h"
#include "layout_checks.h"

#include "network_membership_update.h"
#include "network_session_messages.h"
#include "matchmaking_hopper.h"
#include "online_round_state.h"

/* What a peer reports of its machine, field by field. The sender and the receiver see the same bytes as
   s_network_message_peer_properties, which holds an s_session_member_properties. The bandwidths are unsigned here.
   A hopper is a matchmaking playlist. The stream reads and writes all sixteen playlist statuses as one list
   starting at row zero. The decoder checks the same entries in four rows of four. */
struct s_message_peer_properties
{
	s_message_header session_id;
	word machine_name[k_machine_name_length];
	word session_name[k_session_name_length];
	long map_load_status;
	long map_load_percent;
	dword downstream_bandwidth;
	dword estimated_bandwidth;
	long address_translation_mode;
	long reachable_member_mask;
	long minimum_latency;
	long average_latency;
	long maximum_latency;
	long hopper_map_status[k_hopper_status_rows][k_hopper_status_columns];
	long online_round_status;
};
CHECK_SIZE(s_message_peer_properties, 0xd0);

/* Write the host's roster as a full list or as changes since a previous version.
   A base_version of NONE selects the full list. A member can move to a new index
   without a change to its properties. A count of 32 changes goes out as zero. */
// @retail 0xadef0
void __stdcall message_membership_update_encode(s_bitstream *stream, long size, s_membership_update *message)
{
	long i;
	bitstream_write_buffer(stream, message, k_session_id_bits);
	bitstream_write_number(stream, message->update_version, k_long_bits);
	if (message->base_version == NONE)
		stream_write_bit(stream, true);
	else
	{
		stream_write_bit(stream, false);
		bitstream_write_number(stream, message->base_version, k_long_bits);
	}
	stream_write_checked(stream, message->member_change_count, k_change_count_bits);
	stream_write_checked(stream, message->player_change_count, k_change_count_bits);

	// An addition has no previous index. A removal has no new index. A move or property update carries both.
	for (i = 0; i < message->member_change_count; i++)
	{
		s_membership_member_change *member_change = &message->member_changes[i];
		if (member_change->previous_member_index == NONE)
			stream_write_bit(stream, false);
		else
		{
			stream_write_bit(stream, true);
			stream_write_checked(stream, member_change->previous_member_index, k_session_index_bits);
		}
		if (member_change->new_member_index == NONE)
			stream_write_bit(stream, false);
		else
		{
			stream_write_bit(stream, true);
			stream_write_checked(stream, member_change->new_member_index, k_session_index_bits);
		}
		bitstream_write_buffer(stream, member_change->machine_identity, k_member_identity_bits);
		stream_write_bit(stream, TEST_FIELD_BIT(member_change->has_property_update_byte));
		if (member_change->has_property_update_byte)
		{
			stream_write_bit(stream, TEST_FIELD_BIT(member_change->has_valid_properties_byte));
			// The machine and session names always travel together.
			stream_write_bit(stream, TEST_FIELD_BIT(member_change->properties.names_changed));
			if (member_change->properties.names_changed)
			{
				long j;
				word *words;
				for (j = 0, words = member_change->properties.machine_name_words; j < k_machine_name_length; j++, words++)
				{
					word value = *words;
					bitstream_write_number(stream, value, k_stream_word_bits);
					if (value == 0)
						break;
				}
				for (j = 0, words = member_change->properties.session_name_words; j < k_session_name_length; j++, words++)
				{
					word value = *words;
					bitstream_write_number(stream, value, k_stream_word_bits);
					if (value == 0)
						break;
				}
			}
			stream_write_bit(stream, TEST_FIELD_BIT(member_change->properties.map_status_changed));
			if (member_change->properties.map_status_changed)
			{
				stream_write_checked(stream, member_change->properties.map_load_status, k_map_load_status_bits);
				stream_write_checked(stream, member_change->properties.map_load_percent, k_map_load_percent_bits);
			}
			// Connection quality includes which peers this machine can reach.
			stream_write_bit(stream, TEST_FIELD_BIT(member_change->properties.network_quality_changed));
			if (member_change->properties.network_quality_changed)
			{
				bitstream_write_buffer(stream, &member_change->properties.downstream_bandwidth_bits, k_long_bits);
				bitstream_write_buffer(stream, &member_change->properties.estimated_bandwidth_bits, k_long_bits);
				stream_write_checked(stream, member_change->properties.address_translation_mode, k_address_translation_bits);
				stream_write_checked(stream, member_change->properties.member_latency[_reachable_member_mask], k_session_mask_bits);
				stream_write_checked(stream, member_change->properties.member_latency[_minimum_latency], k_latency_bits);
				stream_write_checked(stream, member_change->properties.member_latency[_average_latency], k_latency_bits);
				stream_write_checked(stream, member_change->properties.member_latency[_maximum_latency], k_latency_bits);
			}
			// The host sends all sixteen playlist statuses if one changes.
			stream_write_bit(stream, TEST_FIELD_BIT(member_change->properties.hopper_map_status_changed));
			if (member_change->properties.hopper_map_status_changed)
			{
				long j;
				for (j = 0; j < k_matchmaking_hopper_count; j++)
					stream_write_checked(stream, member_change->properties.map_status[0][j], k_hopper_map_status_bits);
			}
			stream_write_bit(stream, TEST_FIELD_BIT(member_change->properties.online_round_status_changed));
			if (member_change->properties.online_round_status_changed)
				stream_write_checked(stream, member_change->properties.online_round_status, k_online_round_status_bits);
		}
	}

	// Only additions carry the player's identity, machine and local slot. Additions and
	// updates omit the settings when the player has no assigned controller.
	for (i = 0; i < message->player_change_count; i++)
	{
		s_membership_player_change *player_change = &message->player_changes[i];
		stream_write_checked(stream, player_change->player_index, k_session_index_bits);
		stream_write_checked(stream, player_change->kind, k_player_change_kind_bits);
		if (player_change->kind == _membership_player_change_add)
		{
			bitstream_write_buffer(stream, player_change->user_identity, k_user_id_bits);
			stream_write_checked(stream, player_change->member_index, k_session_index_bits);
			stream_write_checked(stream, player_change->local_user_index, k_machine_player_slot_bits);
		}
		stream_write_bit(stream, TEST_FIELD_BIT(player_change->has_property_update));
		if (player_change->has_property_update)
		{
			stream_write_checked(stream, player_change->controller_index, k_controller_index_bits);
			player_properties_encode(stream, player_change->requested_properties);
			player_properties_encode(stream, player_change->assigned_properties);
			bitstream_write_number(stream, player_change->voice_flags, k_long_bits);
		}
	}
	/* A full roster or a change in the leader's member index includes that index. */
	stream_write_bit(stream, TEST_FIELD_BIT(message->has_leader_byte));
	if (message->has_leader_byte)
		stream_write_checked(stream, message->leader_index, k_session_index_bits);
}

/* Read a full roster or its changes and return true if the stream has enough data,
   the values pass their range checks, each member change has an old or new index
   and any base version precedes the new version. The peer needs that base version
   to apply the changes. network_session_handle_membership_update checks that later. */
// @retail 0xae7f0
bool __stdcall message_membership_update_decode(s_bitstream *stream, long size, s_membership_update *message)
{
	long i;
	bool valid = true;
	bitstream_read_buffer(stream, message, k_session_id_bits);
	message->update_version = bitstream_read_number(stream, k_long_bits);
	if (bitstream_read_flag(stream))
		message->base_version = NONE;
	else
		message->base_version = bitstream_read_number(stream, k_long_bits);
	message->member_change_count = (short)bitstream_read_number(stream, k_change_count_bits);
	message->player_change_count = (short)bitstream_read_number(stream, k_change_count_bits);
	if (message->member_change_count < 0 || message->member_change_count > k_membership_update_maximum_changes ||
		message->player_change_count < 0 || message->player_change_count > k_membership_update_maximum_changes)
		valid = false;
	else
	{
		// The changes of the members.
		for (i = 0; i < message->member_change_count; i++)
		{
			s_membership_member_change *member_change = &message->member_changes[i];
			if (bitstream_read_flag(stream))
			{
				member_change->previous_member_index = (short)bitstream_read_number(stream, k_session_index_bits);
				if (valid && member_change->previous_member_index >= 0 && member_change->previous_member_index < MAXIMUM_PLAYERS_PER_SESSION)
					valid = true;
				else
					valid = false;
			}
			else
				member_change->previous_member_index = NONE;
			if (bitstream_read_flag(stream))
			{
				member_change->new_member_index = (short)bitstream_read_number(stream, k_session_index_bits);
				if (valid && member_change->new_member_index >= 0 && member_change->new_member_index < MAXIMUM_PLAYERS_PER_SESSION)
					valid = true;
				else
					valid = false;
			}
			else
				member_change->new_member_index = NONE;
			// A change with neither index cannot add, move or remove a member.
			if (valid && (member_change->previous_member_index != NONE || member_change->new_member_index != NONE))
				valid = true;
			else
				valid = false;
			bitstream_read_buffer(stream, member_change->machine_identity, k_member_identity_bits);
			member_change->has_property_update_byte = bitstream_read_flag(stream);
			if (member_change->has_property_update_byte)
			{
				member_change->has_valid_properties_byte = bitstream_read_flag(stream);
				// All property groups for a new machine, otherwise only the changed groups.
				member_change->properties.names_changed = bitstream_read_flag(stream);
				if (member_change->properties.names_changed)
				{
					bitstream_read_wide_string(stream, member_change->properties.machine_name_words, k_machine_name_length);
					bitstream_read_wide_string(stream, member_change->properties.session_name_words, k_session_name_length);
				}
				member_change->properties.map_status_changed = bitstream_read_flag(stream);
				if (member_change->properties.map_status_changed)
				{
					member_change->properties.map_load_status = bitstream_read_number(stream, k_map_load_status_bits);
					member_change->properties.map_load_percent = bitstream_read_number(stream, k_map_load_percent_bits);
					if (valid && member_change->properties.map_load_status >= 0 &&
						member_change->properties.map_load_status < k_map_load_status_count &&
						member_change->properties.map_load_percent >= 0 && member_change->properties.map_load_percent <= 100)
						valid = true;
					else
						valid = false;
				}
				// The receiver accepts latencies up to two seconds.
				member_change->properties.network_quality_changed = bitstream_read_flag(stream);
				if (member_change->properties.network_quality_changed)
				{
					bitstream_read_buffer(stream, &member_change->properties.downstream_bandwidth_bits, k_long_bits);
					bitstream_read_buffer(stream, &member_change->properties.estimated_bandwidth_bits, k_long_bits);
					member_change->properties.address_translation_mode = bitstream_read_number(stream, k_address_translation_bits);
					member_change->properties.member_latency[_reachable_member_mask] = bitstream_read_number(stream, k_session_mask_bits);
					member_change->properties.member_latency[_minimum_latency] = bitstream_read_number(stream, k_latency_bits);
					member_change->properties.member_latency[_average_latency] = bitstream_read_number(stream, k_latency_bits);
					member_change->properties.member_latency[_maximum_latency] = bitstream_read_number(stream, k_latency_bits);
					if (valid &&
						member_change->properties.member_latency[_minimum_latency] >= 0 &&
						member_change->properties.member_latency[_minimum_latency] <= k_member_latency_maximum &&
						member_change->properties.member_latency[_average_latency] >= 0 &&
						member_change->properties.member_latency[_average_latency] <= k_member_latency_maximum &&
						member_change->properties.member_latency[_maximum_latency] >= 0 &&
						member_change->properties.member_latency[_maximum_latency] <= k_member_latency_maximum)
						valid = true;
					else
						valid = false;
				}
				// The receiver checks map availability four playlists at a time.
				member_change->properties.hopper_map_status_changed = bitstream_read_flag(stream);
				if (member_change->properties.hopper_map_status_changed)
				{
					long j;
					for (j = 0; j < k_matchmaking_hopper_count; j++)
						member_change->properties.map_status[0][j] = bitstream_read_number(stream, k_hopper_map_status_bits);
					for (j = 0; j < k_hopper_status_rows; j++)
					{
						long k;
						for (k = 0; k < k_hopper_status_columns; k++)
						{
							if (valid && member_change->properties.map_status[j][k] >= 0 &&
								member_change->properties.map_status[j][k] < k_hopper_map_status_count)
								valid = true;
							else
								valid = false;
						}
					}
				}
				member_change->properties.online_round_status_changed = stream_read_bit(stream);
				if (member_change->properties.online_round_status_changed)
				{
					member_change->properties.online_round_status = bitstream_read_number(stream, k_online_round_status_bits);
					if (valid && member_change->properties.online_round_status >= 0 &&
						member_change->properties.online_round_status < k_online_round_status_count)
						valid = true;
					else
						valid = false;
				}
			}
		}

		// The changes of the players.
		for (i = 0; i < message->player_change_count; i++)
		{
			s_membership_player_change *player_change = &message->player_changes[i];
			player_change->player_index = (short)bitstream_read_number(stream, k_session_index_bits);
			player_change->kind = (short)bitstream_read_number(stream, k_player_change_kind_bits);
			if (valid && player_change->player_index >= 0 && player_change->player_index < MAXIMUM_PLAYERS_PER_SESSION &&
				player_change->kind >= 0 && player_change->kind < k_membership_player_change_kind_count)
				valid = true;
			else
				valid = false;
			if (player_change->kind == _membership_player_change_add)
			{
				bitstream_read_buffer(stream, player_change->user_identity, k_user_id_bits);
				player_change->member_index = (short)bitstream_read_number(stream, k_session_index_bits);
				player_change->local_user_index = (short)bitstream_read_number(stream, k_machine_player_slot_bits);
				if (valid && player_change->member_index >= 0 && player_change->member_index < MAXIMUM_PLAYERS_PER_SESSION &&
					player_change->local_user_index >= 0 && player_change->local_user_index < MAXIMUM_PLAYERS_PER_MACHINE)
					valid = true;
				else
					valid = false;
			}
			// Both requested and assigned player settings must be valid.
			player_change->has_property_update = stream_read_bit(stream);
			if (player_change->has_property_update)
			{
				player_change->controller_index = bitstream_read_number(stream, k_controller_index_bits);
				bool entry_valid = valid && player_change->controller_index >= 0 &&
					player_change->controller_index < MAXIMUM_PLAYERS_PER_MACHINE;
				byte requested_valid = player_properties_decode(stream, player_change->requested_properties);
				entry_valid = entry_valid && requested_valid;
				byte assigned_valid = player_properties_decode(stream, player_change->assigned_properties);
				valid = entry_valid && assigned_valid;
				player_change->voice_flags = bitstream_read_number(stream, k_long_bits);
			}
		}
	}

	// A complete roster update includes the leader's index. A partial update
	// includes it only when the index changes.
	bool has_leader = stream_read_bit(stream);
	/* The original reads the pointer back from its stack here. */
	message = *(s_membership_update *volatile *)&message;
	message->has_leader_byte = has_leader;
	if (message->has_leader_byte)
		message->leader_index = bitstream_read_number(stream, k_session_index_bits);
	if (valid && !stream_overflowed(stream) && (message->base_version == NONE || message->base_version < message->update_version))
		return true;
	return false;
}

/* Write the peer's full set of properties for the host. The next membership update can
   carry only the groups of properties that changed. */
// @retail 0xaedb0
void __stdcall message_peer_properties_encode(s_bitstream *stream, long size, s_message_peer_properties *message)
{
	long i;
	bitstream_write_buffer(stream, message, k_session_id_bits);
	word *words;
	for (i = 0, words = message->machine_name; i < k_machine_name_length; i++, words++)
	{
		word wide_char_unit = *words;
		bitstream_write_number(stream, wide_char_unit, k_stream_word_bits);
		if (wide_char_unit == 0)
			break;
	}
	for (i = 0, words = message->session_name; i < k_session_name_length; i++, words++)
	{
		word wide_char_unit = *words;
		bitstream_write_number(stream, wide_char_unit, k_stream_word_bits);
		if (wide_char_unit == 0)
			break;
	}
	stream_write_checked(stream, message->map_load_status, k_map_load_status_bits);
	stream_write_checked(stream, message->map_load_percent, k_map_load_percent_bits);
	bitstream_write_buffer(stream, &message->downstream_bandwidth, k_long_bits);
	bitstream_write_buffer(stream, &message->estimated_bandwidth, k_long_bits);
	stream_write_checked(stream, message->address_translation_mode, k_address_translation_bits);
	stream_write_checked(stream, message->reachable_member_mask, k_session_mask_bits);
	stream_write_checked(stream, message->minimum_latency, k_latency_bits);
	stream_write_checked(stream, message->average_latency, k_latency_bits);
	stream_write_checked(stream, message->maximum_latency, k_latency_bits);
	for (i = 0; i < k_matchmaking_hopper_count; i++)
		stream_write_checked(stream, message->hopper_map_status[0][i], k_hopper_map_status_bits);
	stream_write_checked(stream, message->online_round_status, k_online_round_status_bits);
}

/* Read a peer's machine properties and return true if the stream has enough data and the map
   status, load percentage, playlist statuses and round status are in range.
   The peer report accepts the full range of each latency field. The membership update decoder
   limits the same values to k_member_latency_maximum. */
// @retail 0xaf050
bool __stdcall message_peer_properties_decode(s_bitstream *stream, long size, s_message_peer_properties *message)
{
	long i;
	bitstream_read_buffer(stream, message, k_session_id_bits);
	read_word_string(stream, message->machine_name, k_machine_name_length);
	read_word_string(stream, message->session_name, k_session_name_length);
	message->map_load_status = bitstream_read_number(stream, k_map_load_status_bits);
	message->map_load_percent = bitstream_read_number(stream, k_map_load_percent_bits);
	bitstream_read_buffer(stream, &message->downstream_bandwidth, k_long_bits);
	bitstream_read_buffer(stream, &message->estimated_bandwidth, k_long_bits);
	message->address_translation_mode = bitstream_read_number(stream, k_address_translation_bits);
	message->reachable_member_mask = bitstream_read_number(stream, k_session_mask_bits);
	message->minimum_latency = bitstream_read_number(stream, k_latency_bits);
	message->average_latency = bitstream_read_number(stream, k_latency_bits);
	message->maximum_latency = bitstream_read_number(stream, k_latency_bits);
	for (i = 0; i < k_matchmaking_hopper_count; i++)
		message->hopper_map_status[0][i] = bitstream_read_number(stream, k_hopper_map_status_bits);
	message->online_round_status = bitstream_read_number(stream, k_online_round_status_bits);
	bool valid = !stream_overflowed(stream);
	if (valid && message->map_load_status >= 0 && message->map_load_status < k_map_load_status_count &&
		message->map_load_percent >= 0 && message->map_load_percent <= 100)
		valid = true;
	else
		valid = false;
	for (i = 0; i < k_hopper_status_rows; i++)
	{
		long j;
		for (j = 0; j < k_hopper_status_columns; j++)
		{
			if (valid && message->hopper_map_status[i][j] >= 0 && message->hopper_map_status[i][j] < k_hopper_map_status_count)
				valid = true;
			else
				valid = false;
		}
	}
	if (valid && message->online_round_status >= 0 && message->online_round_status < k_online_round_status_count)
		return true;
	return false;
}

// Writes the machine that is to lead the session or, in a boot message, to leave it.
// @retail 0xaf1f0
void __stdcall message_delegate_leadership_encode(s_bitstream *stream, long size, s_network_message_peer_identity *message)
{
	bitstream_write_buffer(stream, message, k_session_id_bits);
	bitstream_write_buffer(stream, &message->identity, k_member_identity_bits);
}

// Reads the machine named by a leadership or boot message and returns true if the message is complete.
// @retail 0xaf220
bool __stdcall message_delegate_leadership_decode(s_bitstream *stream, long size, s_network_message_peer_identity *message)
{
	bitstream_read_buffer(stream, message, k_session_id_bits);
	bitstream_read_buffer(stream, &message->identity, k_member_identity_bits);
	if (!stream_overflowed(stream))
		return true;
	return false;
}

/* Writes a peer's request to add one of its players. The host uses the slot and player identity
   to add the player with the requested properties and voice flags. */
// @retail 0xaf270
void __stdcall message_player_add_encode(s_bitstream *stream, long size, s_network_message_player_add *message)
{
	bitstream_write_buffer(stream, message, k_session_id_bits);
	stream_write_checked(stream, message->slot, k_machine_player_slot_bits);
	bitstream_write_buffer(stream, message->identity, k_user_id_bits);
	stream_write_checked(stream, message->controller_index, k_controller_index_bits);
	player_properties_encode(stream, message->properties);
	bitstream_write_number(stream, message->voice_flags, k_long_bits);
}

// Reads a request to add a player and returns true if it is complete and the settings, slot and controller are valid.
// @retail 0xaf320
bool __stdcall message_player_add_decode(s_bitstream *stream, long size, s_network_message_player_add *message)
{
	bitstream_read_buffer(stream, message, k_session_id_bits);
	message->slot = bitstream_read_number(stream, k_machine_player_slot_bits);
	bitstream_read_buffer(stream, message->identity, k_user_id_bits);
	message->controller_index = bitstream_read_number(stream, k_controller_index_bits);
	bool valid = player_properties_decode(stream, message->properties);
	message->voice_flags = bitstream_read_number(stream, k_long_bits);
	if (valid && !stream_overflowed(stream) && message->slot >= 0 && message->slot < MAXIMUM_PLAYERS_PER_MACHINE &&
		message->controller_index >= 0 && message->controller_index < MAXIMUM_PLAYERS_PER_MACHINE)
		return true;
	return false;
}

/* Writes the host's refusal to add a player. It echoes the slot and player identity so the peer
   can match it to its request. */
// @retail 0xaf3c0
void __stdcall message_player_refuse_encode(s_bitstream *stream, long size, s_network_message_player_refuse *message)
{
	bitstream_write_buffer(stream, message, k_session_id_bits);
	stream_write_checked(stream, message->slot, k_machine_player_slot_bits);
	bitstream_write_buffer(stream, message->identity, k_user_id_bits);
}

// Reads the refusal of a player and returns true if it is complete and the slot is in range.
// @retail 0xaf430
bool __stdcall message_player_refuse_decode(s_bitstream *stream, long size, s_network_message_player_refuse *message)
{
	bitstream_read_buffer(stream, message, k_session_id_bits);
	message->slot = bitstream_read_number(stream, k_machine_player_slot_bits);
	bitstream_read_buffer(stream, message->identity, k_user_id_bits);
	if (!stream_overflowed(stream) && message->slot >= 0 && message->slot < MAXIMUM_PLAYERS_PER_MACHINE)
		return true;
	return false;
}

/* Writes a peer's request to remove one of its players. The host finds the member from the channel,
   so the local slot alone identifies the player. */
// @retail 0xaf490
void __stdcall message_player_remove_encode(s_bitstream *stream, long size, s_network_message_player_remove *message)
{
	bitstream_write_buffer(stream, message, k_session_id_bits);
	stream_write_checked(stream, message->slot, k_machine_player_slot_bits);
}

// Reads a request to remove a player and returns true if it is complete and the slot is in range.
// @retail 0xaf4f0
bool __stdcall message_player_remove_decode(s_bitstream *stream, long size, s_network_message_player_remove *message)
{
	bitstream_read_buffer(stream, message, k_session_id_bits);
	message->slot = bitstream_read_number(stream, k_machine_player_slot_bits);
	if (!stream_overflowed(stream) && message->slot >= 0 && message->slot < MAXIMUM_PLAYERS_PER_MACHINE)
		return true;
	return false;
}

/* Writes a peer's new settings for one of its players: the controller, requested properties and voice flags.
   The player must already have the slot. */
// @retail 0xaf540
void __stdcall message_player_properties_encode(s_bitstream *stream, long size, s_network_message_player_properties *message)
{
	bitstream_write_buffer(stream, message, k_session_id_bits);
	stream_write_checked(stream, message->slot, k_machine_player_slot_bits);
	stream_write_checked(stream, message->controller_index, k_controller_index_bits);
	player_properties_encode(stream, message->properties);
	bitstream_write_number(stream, message->voice_flags, k_long_bits);
}

// Reads a player's new settings and returns true if they are complete and the settings, slot and controller are valid.
// @retail 0xaf5f0
bool __stdcall message_player_properties_decode(s_bitstream *stream, long size, s_network_message_player_properties *message)
{
	bitstream_read_buffer(stream, message, k_session_id_bits);
	message->slot = bitstream_read_number(stream, k_machine_player_slot_bits);
	message->controller_index = bitstream_read_number(stream, k_controller_index_bits);
	bool valid = player_properties_decode(stream, message->properties);
	message->voice_flags = bitstream_read_number(stream, k_long_bits);
	if (valid && !stream_overflowed(stream) && message->slot >= 0 && message->slot < MAXIMUM_PLAYERS_PER_MACHINE &&
		message->controller_index >= 0 && message->controller_index < MAXIMUM_PLAYERS_PER_MACHINE)
		return true;
	return false;
}

// Registers the eight membership messages with their sizes, encoders and decoders.
// @retail 0xaf680
void network_message_types_register_session_membership(c_network_message_type_table *collection)
{
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_membership_update, "membership-update", sizeof(s_membership_update),
		message_membership_update_encode, message_membership_update_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_peer_properties, "peer-properties",
		sizeof(s_network_message_peer_properties),
		message_peer_properties_encode, message_peer_properties_decode);
	// Delegating leadership and booting a machine both send just the session ID and machine identity.
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_delegate_leader, "delegate-leadership",
		sizeof(s_network_message_peer_identity),
		message_delegate_leadership_encode, message_delegate_leadership_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_boot_machine, "boot-machine", sizeof(s_network_message_peer_identity),
		message_delegate_leadership_encode, message_delegate_leadership_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_player_add, "player-add", sizeof(s_network_message_player_add),
		message_player_add_encode, message_player_add_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_player_refuse, "player-refuse", sizeof(s_network_message_player_refuse),
		message_player_refuse_encode, message_player_refuse_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_player_remove, "player-remove", sizeof(s_network_message_player_remove),
		message_player_remove_encode, message_player_remove_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_player_properties, "player-properties",
		sizeof(s_network_message_player_properties),
		message_player_properties_encode, message_player_properties_decode);
}
