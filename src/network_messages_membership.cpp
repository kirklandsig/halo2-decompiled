// @flags /O2 /Gr
/* These messages keep the session roster in sync. Peers report their machine and local players,
   and the host sends membership changes to the session. */

#include "base_definitions.h"
#include "bitstream.h"
#include "bitstream_vectors.h"
#include "network_message_types.h"
#include "network_session_codecs.h"
#include "layout_checks.h"

#include "network_membership_update.h"

struct s_message_peer_properties
{
	s_message_header header;
	word name[16];
	word description[32];
	long map_load_status;
	long map_load_percent;
	dword downstream_bandwidth;
	dword estimated_bandwidth;
	long address_translation_mode;
	long reachable_member_mask;
	long minimum_latency;
	long average_latency;
	long maximum_latency;
	long values[4][4];
	long cell;
};
CHECK_SIZE(s_message_peer_properties, 0xd0);

/* Delegating leadership and removing a machine both take the target member's 36-byte identity. */
struct s_message_delegate_leader
{
	s_message_header header;
	byte data[0x24];
};
CHECK_SIZE(s_message_delegate_leader, 0x2c);

/* Player requests and refusals use the four local slots on the requesting machine.
   The two-bit slot index is independent of the controller assigned to the player. */
struct s_message_player_add
{
	s_message_header header;
	long index;
	byte user_identity[0xc];
	long controller_index;
	byte properties[0x90];
	dword value;
};
CHECK_SIZE(s_message_player_add, 0xb0);

struct s_message_player_refuse
{
	s_message_header header;
	long index;
	byte user_identity[0xc];
};
CHECK_SIZE(s_message_player_refuse, 0x18);

struct s_message_player_remove
{
	s_message_header header;
	long index;
};
CHECK_SIZE(s_message_player_remove, 0xc);

struct s_message_player_properties
{
	s_message_header header;
	long index;
	long controller_index;
	byte properties[0x90];
	dword value;
};
CHECK_SIZE(s_message_player_properties, 0xa4);

/* The host sends a full roster when base_version is NONE. Otherwise it sends only changes
   since that version. A member can move to a new index without a change to its properties. */
// @retail 0xadef0
void __stdcall message_membership_update_encode(s_bitstream *stream, long size, s_membership_update *message)
{
	long i;
	bitstream_write_buffer(stream, message, 0x40);
	bitstream_write_number(stream, message->update_version, 0x20);
	if (message->base_version == NONE)
		stream_write_bit(stream, true);
	else
	{
		stream_write_bit(stream, false);
		bitstream_write_number(stream, message->base_version, 0x20);
	}
	stream_write_checked(stream, message->member_change_count, 5);
	stream_write_checked(stream, message->player_change_count, 5);
	for (i = 0; i < message->member_change_count; i++)
	{
		s_membership_member_change *member_change = &message->member_changes[i];
		if (member_change->previous_member_index == NONE)
			stream_write_bit(stream, false);
		else
		{
			stream_write_bit(stream, true);
			stream_write_checked(stream, member_change->previous_member_index, 4);
		}
		if (member_change->new_member_index == NONE)
			stream_write_bit(stream, false);
		else
		{
			stream_write_bit(stream, true);
			stream_write_checked(stream, member_change->new_member_index, 4);
		}
		bitstream_write_buffer(stream, member_change->machine_identity, 0x120);
		stream_write_bit(stream, TEST_FIELD_BIT(member_change->has_property_update_byte));
		if (member_change->has_property_update_byte)
		{
			stream_write_bit(stream, TEST_FIELD_BIT(member_change->has_valid_properties_byte));
			stream_write_bit(stream, TEST_FIELD_BIT(member_change->properties.has_names));
			if (member_change->properties.has_names)
			{
				long j;
				word *words;
				for (j = 0, words = member_change->properties.name_words; j < 16; j++, words++)
				{
					word value = *words;
					bitstream_write_number(stream, value, 16);
					if (value == 0)
						break;
				}
				for (j = 0, words = member_change->properties.description_words; j < 32; j++, words++)
				{
					word value = *words;
					bitstream_write_number(stream, value, 16);
					if (value == 0)
						break;
				}
			}
			stream_write_bit(stream, TEST_FIELD_BIT(member_change->properties.has_map_status));
			if (member_change->properties.has_map_status)
			{
				stream_write_checked(stream, member_change->properties.map_load_status, 3);
				stream_write_checked(stream, member_change->properties.map_load_percent, 7);
			}
			stream_write_bit(stream, TEST_FIELD_BIT(member_change->properties.has_network_quality));
			if (member_change->properties.has_network_quality)
			{
				bitstream_write_buffer(stream, &member_change->properties.downstream_bandwidth_bits, 0x20);
				bitstream_write_buffer(stream, &member_change->properties.estimated_bandwidth_bits, 0x20);
				stream_write_checked(stream, member_change->properties.address_translation_mode, 2);
				stream_write_checked(stream, member_change->properties.member_latency[_reachable_member_mask], 16);
				stream_write_checked(stream, member_change->properties.member_latency[_minimum_latency], 11);
				stream_write_checked(stream, member_change->properties.member_latency[_average_latency], 11);
				stream_write_checked(stream, member_change->properties.member_latency[_maximum_latency], 11);
			}
			stream_write_bit(stream, TEST_FIELD_BIT(member_change->properties.has_hopper_map_status));
			if (member_change->properties.has_hopper_map_status)
			{
				long j;
				for (j = 0; j < 16; j++)
					stream_write_checked(stream, member_change->properties.map_status[0][j], 2);
			}
			stream_write_bit(stream, TEST_FIELD_BIT(member_change->properties.has_round_status));
			if (member_change->properties.has_round_status)
				stream_write_checked(stream, member_change->properties.online_round_status, 4);
		}
	}
	for (i = 0; i < message->player_change_count; i++)
	{
		s_membership_player_change *player_change = &message->player_changes[i];
		stream_write_checked(stream, player_change->player_index, 4);
		stream_write_checked(stream, player_change->kind, 2);
		if (player_change->kind == 1)
		{
			bitstream_write_buffer(stream, player_change->user_identity, 0x60);
			stream_write_checked(stream, player_change->member_index, 4);
			stream_write_checked(stream, player_change->local_user_index, 2);
		}
		stream_write_bit(stream, TEST_FIELD_BIT(player_change->has_property_update));
		if (player_change->has_property_update)
		{
			stream_write_checked(stream, player_change->controller_index, 2);
			player_properties_encode(stream, player_change->requested_properties);
			player_properties_encode(stream, player_change->assigned_properties);
			bitstream_write_number(stream, player_change->voice_bits, 0x20);
		}
	}
	/* A full roster or a change of leader includes the leader's member index. */
	stream_write_bit(stream, TEST_FIELD_BIT(message->has_leader_byte));
	if (message->has_leader_byte)
		stream_write_checked(stream, message->leader_index, 4);
}

/* Each member change needs an old or new index. A base version must precede the new version.
   network_session_handle_membership_update also checks that it matches the local roster. */
// @retail 0xae7f0
bool __stdcall message_membership_update_decode(s_bitstream *stream, long size, s_membership_update *message)
{
	long i;
	bool valid = true;
	bitstream_read_buffer(stream, message, 0x40);
	message->update_version = bitstream_read_number(stream, 0x20);
	if (bitstream_read_flag(stream))
		message->base_version = NONE;
	else
		message->base_version = bitstream_read_number(stream, 0x20);
	message->member_change_count = (short)bitstream_read_number(stream, 5);
	message->player_change_count = (short)bitstream_read_number(stream, 5);
	if (message->member_change_count < 0 || message->member_change_count > 32 || message->player_change_count < 0 || message->player_change_count > 32)
		valid = false;
	else
	{
		for (i = 0; i < message->member_change_count; i++)
		{
			s_membership_member_change *member_change = &message->member_changes[i];
			if (bitstream_read_flag(stream))
			{
				member_change->previous_member_index = (short)bitstream_read_number(stream, 4);
				if (valid && member_change->previous_member_index >= 0 && member_change->previous_member_index < 16)
					valid = true;
				else
					valid = false;
			}
			else
				member_change->previous_member_index = -1;
			if (bitstream_read_flag(stream))
			{
				member_change->new_member_index = (short)bitstream_read_number(stream, 4);
				if (valid && member_change->new_member_index >= 0 && member_change->new_member_index < 16)
					valid = true;
				else
					valid = false;
			}
			else
				member_change->new_member_index = -1;
			if (valid && (member_change->previous_member_index != -1 || member_change->new_member_index != -1))
				valid = true;
			else
				valid = false;
			bitstream_read_buffer(stream, member_change->machine_identity, 0x120);
			member_change->has_property_update_byte = bitstream_read_flag(stream);
			if (member_change->has_property_update_byte)
			{
				member_change->has_valid_properties_byte = bitstream_read_flag(stream);
				member_change->properties.has_names = bitstream_read_flag(stream);
				if (member_change->properties.has_names)
				{
					bitstream_read_wide_string(stream, member_change->properties.name_words, 16);
					bitstream_read_wide_string(stream, member_change->properties.description_words, 32);
				}
				member_change->properties.has_map_status = bitstream_read_flag(stream);
				if (member_change->properties.has_map_status)
				{
					member_change->properties.map_load_status = bitstream_read_number(stream, 3);
					member_change->properties.map_load_percent = bitstream_read_number(stream, 7);
					if (valid && member_change->properties.map_load_status >= 0 && member_change->properties.map_load_status < 5 && member_change->properties.map_load_percent >= 0 && member_change->properties.map_load_percent <= 100)
						valid = true;
					else
						valid = false;
				}
				member_change->properties.has_network_quality = bitstream_read_flag(stream);
				if (member_change->properties.has_network_quality)
				{
					bitstream_read_buffer(stream, &member_change->properties.downstream_bandwidth_bits, 0x20);
					bitstream_read_buffer(stream, &member_change->properties.estimated_bandwidth_bits, 0x20);
					member_change->properties.address_translation_mode = bitstream_read_number(stream, 2);
					member_change->properties.member_latency[_reachable_member_mask] = bitstream_read_number(stream, 16);
					member_change->properties.member_latency[_minimum_latency] = bitstream_read_number(stream, 11);
					member_change->properties.member_latency[_average_latency] = bitstream_read_number(stream, 11);
					member_change->properties.member_latency[_maximum_latency] = bitstream_read_number(stream, 11);
					if (valid &&
						member_change->properties.member_latency[_minimum_latency] >= 0 &&
						member_change->properties.member_latency[_minimum_latency] <= 2000 &&
						member_change->properties.member_latency[_average_latency] >= 0 &&
						member_change->properties.member_latency[_average_latency] <= 2000 &&
						member_change->properties.member_latency[_maximum_latency] >= 0 &&
						member_change->properties.member_latency[_maximum_latency] <= 2000)
						valid = true;
					else
						valid = false;
				}
				member_change->properties.has_hopper_map_status = bitstream_read_flag(stream);
				if (member_change->properties.has_hopper_map_status)
				{
					long j;
					for (j = 0; j < 16; j++)
						member_change->properties.map_status[0][j] = bitstream_read_number(stream, 2);
					for (j = 0; j < 4; j++)
					{
						long k;
						for (k = 0; k < 4; k++)
						{
							if (valid && member_change->properties.map_status[j][k] >= 0 && member_change->properties.map_status[j][k] < 4)
								valid = true;
							else
								valid = false;
						}
					}
				}
				member_change->properties.has_round_status = stream_read_bit(stream);
				if (member_change->properties.has_round_status)
				{
					member_change->properties.online_round_status = bitstream_read_number(stream, 4);
					if (valid && member_change->properties.online_round_status >= 0 && member_change->properties.online_round_status < 9)
						valid = true;
					else
						valid = false;
				}
			}
		}
		for (i = 0; i < message->player_change_count; i++)
		{
			s_membership_player_change *player_change = &message->player_changes[i];
			player_change->player_index = (short)bitstream_read_number(stream, 4);
			player_change->kind = (short)bitstream_read_number(stream, 2);
			if (valid && player_change->player_index >= 0 && player_change->player_index < 16 && player_change->kind >= 0 && player_change->kind < 3)
				valid = true;
			else
				valid = false;
			if (player_change->kind == 1)
			{
				bitstream_read_buffer(stream, player_change->user_identity, 0x60);
				player_change->member_index = (short)bitstream_read_number(stream, 4);
				player_change->local_user_index = (short)bitstream_read_number(stream, 2);
				if (valid && player_change->member_index >= 0 && player_change->member_index < 16 && player_change->local_user_index >= 0 && player_change->local_user_index < 4)
					valid = true;
				else
					valid = false;
			}
			player_change->has_property_update = stream_read_bit(stream);
			if (player_change->has_property_update)
			{
				player_change->controller_index = bitstream_read_number(stream, 2);
				bool ok = valid && player_change->controller_index >= 0 && player_change->controller_index < 4;
				byte first = player_properties_decode(stream, player_change->requested_properties);
				ok = ok && first;
				byte second = player_properties_decode(stream, player_change->assigned_properties);
				valid = ok && second;
				player_change->voice_bits = bitstream_read_number(stream, 0x20);
			}
		}
	}
	bool tail_flag = stream_read_bit(stream);
	/* The pointer is read again to match the original code. */
	message = *(s_membership_update *volatile *)&message;
	message->has_leader_byte = tail_flag;
	if (message->has_leader_byte)
		message->leader_index = bitstream_read_number(stream, 4);
	if (valid && !stream_overflowed(stream) && (message->base_version == NONE || message->base_version < message->update_version))
		return true;
	return false;
}

/* A peer sends its full set of properties to the host. The next membership update can
   carry only the groups of properties that changed. */
// @retail 0xaedb0
void __stdcall message_peer_properties_encode(s_bitstream *stream, long size, s_message_peer_properties *message)
{
	long i;
	bitstream_write_buffer(stream, message, 0x40);
	word *words;
	for (i = 0, words = message->name; i < 16; i++, words++)
	{
		word wide_char_unit = *words;
		bitstream_write_number(stream, wide_char_unit, 16);
		if (wide_char_unit == 0)
			break;
	}
	for (i = 0, words = message->description; i < 32; i++, words++)
	{
		word wide_char_unit = *words;
		bitstream_write_number(stream, wide_char_unit, 16);
		if (wide_char_unit == 0)
			break;
	}
	stream_write_checked(stream, message->map_load_status, 3);
	stream_write_checked(stream, message->map_load_percent, 7);
	bitstream_write_buffer(stream, &message->downstream_bandwidth, 0x20);
	bitstream_write_buffer(stream, &message->estimated_bandwidth, 0x20);
	stream_write_checked(stream, message->address_translation_mode, 2);
	stream_write_checked(stream, message->reachable_member_mask, 16);
	stream_write_checked(stream, message->minimum_latency, 11);
	stream_write_checked(stream, message->average_latency, 11);
	stream_write_checked(stream, message->maximum_latency, 11);
	for (i = 0; i < 16; i++)
		stream_write_checked(stream, message->values[0][i], 2);
	stream_write_checked(stream, message->cell, 4);
}

/* The peer report accepts the full 11 bits for each latency. The membership update decoder
   limits the same values to 2,000. */
// @retail 0xaf050
bool __stdcall message_peer_properties_decode(s_bitstream *stream, long size, s_message_peer_properties *message)
{
	long i;
	bitstream_read_buffer(stream, message, 0x40);
	read_word_string(stream, message->name, 16);
	read_word_string(stream, message->description, 32);
	message->map_load_status = bitstream_read_number(stream, 3);
	message->map_load_percent = bitstream_read_number(stream, 7);
	bitstream_read_buffer(stream, &message->downstream_bandwidth, 0x20);
	bitstream_read_buffer(stream, &message->estimated_bandwidth, 0x20);
	message->address_translation_mode = bitstream_read_number(stream, 2);
	message->reachable_member_mask = bitstream_read_number(stream, 16);
	message->minimum_latency = bitstream_read_number(stream, 11);
	message->average_latency = bitstream_read_number(stream, 11);
	message->maximum_latency = bitstream_read_number(stream, 11);
	for (i = 0; i < 16; i++)
		message->values[0][i] = bitstream_read_number(stream, 2);
	message->cell = bitstream_read_number(stream, 4);
	bool valid = !stream_overflowed(stream);
	if (valid && message->map_load_status >= 0 && message->map_load_status < 5 && message->map_load_percent >= 0 && message->map_load_percent <= 100)
		valid = true;
	else
		valid = false;
	for (i = 0; i < 4; i++)
	{
		long j;
		for (j = 0; j < 4; j++)
		{
			if (valid && message->values[i][j] >= 0 && message->values[i][j] < 4)
				valid = true;
			else
				valid = false;
		}
	}
	if (valid && message->cell >= 0 && message->cell < 9)
		return true;
	return false;
}

// @retail 0xaf1f0
void __stdcall message_delegate_leadership_encode(s_bitstream *stream, long size, s_message_delegate_leader *message)
{
	bitstream_write_buffer(stream, message, 0x40);
	bitstream_write_buffer(stream, message->data, 0x120);
}

// @retail 0xaf220
bool __stdcall message_delegate_leadership_decode(s_bitstream *stream, long size, s_message_delegate_leader *message)
{
	bitstream_read_buffer(stream, message, 0x40);
	bitstream_read_buffer(stream, message->data, 0x120);
	if (!stream_overflowed(stream))
		return true;
	return false;
}

/* The host uses the slot and player identity to add a player with the requested properties
   and voice flags. */
// @retail 0xaf270
void __stdcall message_player_add_encode(s_bitstream *stream, long size, s_message_player_add *message)
{
	bitstream_write_buffer(stream, message, 0x40);
	stream_write_checked(stream, message->index, 2);
	bitstream_write_buffer(stream, message->user_identity, 0x60);
	stream_write_checked(stream, message->controller_index, 2);
	player_properties_encode(stream, message->properties);
	bitstream_write_number(stream, message->value, 0x20);
}

// @retail 0xaf320
bool __stdcall message_player_add_decode(s_bitstream *stream, long size, s_message_player_add *message)
{
	bitstream_read_buffer(stream, message, 0x40);
	message->index = bitstream_read_number(stream, 2);
	bitstream_read_buffer(stream, message->user_identity, 0x60);
	message->controller_index = bitstream_read_number(stream, 2);
	bool valid = player_properties_decode(stream, message->properties);
	message->value = bitstream_read_number(stream, 0x20);
	if (valid && !stream_overflowed(stream) && message->index >= 0 && message->index < 4 && message->controller_index >= 0 && message->controller_index < 4)
		return true;
	return false;
}

/* A refusal echoes the slot and player identity so the peer can match it to its request. */
// @retail 0xaf3c0
void __stdcall message_player_refuse_encode(s_bitstream *stream, long size, s_message_player_refuse *message)
{
	bitstream_write_buffer(stream, message, 0x40);
	stream_write_checked(stream, message->index, 2);
	bitstream_write_buffer(stream, message->user_identity, 0x60);
}

// @retail 0xaf430
bool __stdcall message_player_refuse_decode(s_bitstream *stream, long size, s_message_player_refuse *message)
{
	bitstream_read_buffer(stream, message, 0x40);
	message->index = bitstream_read_number(stream, 2);
	bitstream_read_buffer(stream, message->user_identity, 0x60);
	if (!stream_overflowed(stream) && message->index >= 0 && message->index < 4)
		return true;
	return false;
}

/* The host finds the member from the channel, so the local slot alone identifies the player. */
// @retail 0xaf490
void __stdcall message_player_remove_encode(s_bitstream *stream, long size, s_message_player_remove *message)
{
	bitstream_write_buffer(stream, message, 0x40);
	stream_write_checked(stream, message->index, 2);
}

// @retail 0xaf4f0
bool __stdcall message_player_remove_decode(s_bitstream *stream, long size, s_message_player_remove *message)
{
	bitstream_read_buffer(stream, message, 0x40);
	message->index = bitstream_read_number(stream, 2);
	if (!stream_overflowed(stream) && message->index >= 0 && message->index < 4)
		return true;
	return false;
}

/* A peer can change the controller, requested properties and voice flags of an occupied slot. */
// @retail 0xaf540
void __stdcall message_player_properties_encode(s_bitstream *stream, long size, s_message_player_properties *message)
{
	bitstream_write_buffer(stream, message, 0x40);
	stream_write_checked(stream, message->index, 2);
	stream_write_checked(stream, message->controller_index, 2);
	player_properties_encode(stream, message->properties);
	bitstream_write_number(stream, message->value, 0x20);
}

// @retail 0xaf5f0
bool __stdcall message_player_properties_decode(s_bitstream *stream, long size, s_message_player_properties *message)
{
	bitstream_read_buffer(stream, message, 0x40);
	message->index = bitstream_read_number(stream, 2);
	message->controller_index = bitstream_read_number(stream, 2);
	bool valid = player_properties_decode(stream, message->properties);
	message->value = bitstream_read_number(stream, 0x20);
	if (valid && !stream_overflowed(stream) && message->index >= 0 && message->index < 4 && message->controller_index >= 0 && message->controller_index < 4)
		return true;
	return false;
}

// @retail 0xaf680
void network_message_types_register_session_membership(c_network_message_type_table *collection)
{
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_membership_update, "membership-update", 0x489c, message_membership_update_encode, message_membership_update_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_peer_properties, "peer-properties", 0xd0, message_peer_properties_encode, message_peer_properties_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_delegate_leader, "delegate-leadership", 0x2c, message_delegate_leadership_encode, message_delegate_leadership_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_boot_machine, "boot-machine", 0x2c, message_delegate_leadership_encode, message_delegate_leadership_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_player_add, "player-add", 0xb0, message_player_add_encode, message_player_add_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_player_refuse, "player-refuse", 0x18, message_player_refuse_encode, message_player_refuse_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_player_remove, "player-remove", 0xc, message_player_remove_encode, message_player_remove_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_player_properties, "player-properties", 0xa4, message_player_properties_encode, message_player_properties_decode);
}
