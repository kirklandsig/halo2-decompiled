// @flags /O2 /Gr
/* These messages keep the session roster in sync. Peers report their machine and local players,
   and the host sends membership changes to the session. Each decoder returns whether the message
   passes its checks. */

#include "base_definitions.h"
#include "bitstream.h"
#include "bitstream_vectors.h"
#include "network_message_types.h"

/* The first 64 bits of each message identify the session. */
struct s_message_header
{
	byte data[8];
};

/* Each 0x104-byte record in players describes a member machine. A missing previous index
   marks an addition. A missing new index marks a removal. */
struct s_message_player
{
	short previous_member_index;
	short new_member_index;
	byte data[0x24];
	byte has_property_update;
	byte has_valid_properties;
	byte unknown2a[2];
	byte has_names;
	word words1[16];
	word words2[32];
	byte has_map_status;
	long map_load_status;
	long map_load_percent;
	byte has_network_quality;
	dword downstream_bandwidth;
	dword estimated_bandwidth;
	long address_translation_mode;
	long reachable_member_mask;
	long minimum_latency;
	long average_latency;
	long maximum_latency;
	byte has_hopper_map_status;
	long values[4][4];
	byte has_round_status;
	long cell;
};
typedef char assert_message_player_size[(sizeof(s_message_player) == 0x104) ? 1 : -1];

/* Each 0x140-byte record in entries changes one player. Kind 0 removes the player, kind 1
   adds the player to a local slot and kind 2 updates an existing player. */
struct s_message_entry
{
	short player_index;
	short kind;
	byte point[0xc];
	short member_index;
	short local_user_index;
	byte flag;
	byte unknown15[3];
	long controller_index;
	byte properties[2][0x90];  /* Requested properties come first, then assigned properties. */
	dword value;
};
typedef char assert_message_entry_size[(sizeof(s_message_entry) == 0x140) ? 1 : -1];

struct s_message_membership_update
{
	s_message_header header;
	long update_version;
	long base_version;
	short player_count;
	short entry_count;
	s_message_player players[32];
	s_message_entry entries[32];
	byte flag;
	long leader_index;
};
typedef char assert_message_membership_update_size[(sizeof(s_message_membership_update) == 0x489c) ? 1 : -1];

struct s_message_peer_properties
{
	s_message_header header;
	word words1[16];
	word words2[32];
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
typedef char assert_message_peer_properties_size[(sizeof(s_message_peer_properties) == 0xd0) ? 1 : -1];

/* Delegating leadership and removing a machine both take the target member's 36-byte identity. */
struct s_message_delegate_leader
{
	s_message_header header;
	byte data[0x24];
};
typedef char assert_message_delegate_leader_size[(sizeof(s_message_delegate_leader) == 0x2c) ? 1 : -1];

/* Player requests and refusals use the four local slots on the requesting machine.
   The two-bit slot index is independent of the controller assigned to the player. */
struct s_message_player_add
{
	s_message_header header;
	long index;
	byte point[0xc];
	long controller_index;
	byte properties[0x90];
	dword value;
};
typedef char assert_message_player_add_size[(sizeof(s_message_player_add) == 0xb0) ? 1 : -1];

struct s_message_player_refuse
{
	s_message_header header;
	long index;
	byte point[0xc];
};
typedef char assert_message_player_refuse_size[(sizeof(s_message_player_refuse) == 0x18) ? 1 : -1];

struct s_message_player_remove
{
	s_message_header header;
	long index;
};
typedef char assert_message_player_remove_size[(sizeof(s_message_player_remove) == 0xc) ? 1 : -1];

struct s_message_player_properties
{
	s_message_header header;
	long index;
	long controller_index;
	byte properties[0x90];
	dword value;
};
typedef char assert_message_player_properties_size[(sizeof(s_message_player_properties) == 0xa4) ? 1 : -1];

/* The host sends a full roster when base_version is NONE. Otherwise it sends only changes
   since that version. A member can move to a new index without a change to its properties. */
// @retail 0xadef0
void __stdcall message_membership_update_encode(s_bitstream *stream, long size, s_message_membership_update *message)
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
	stream_write_checked(stream, message->player_count, 5);
	stream_write_checked(stream, message->entry_count, 5);
	for (i = 0; i < message->player_count; i++)
	{
		s_message_player *player = &message->players[i];
		if (player->previous_member_index == NONE)
			stream_write_bit(stream, false);
		else
		{
			stream_write_bit(stream, true);
			stream_write_checked(stream, player->previous_member_index, 4);
		}
		if (player->new_member_index == NONE)
			stream_write_bit(stream, false);
		else
		{
			stream_write_bit(stream, true);
			stream_write_checked(stream, player->new_member_index, 4);
		}
		bitstream_write_buffer(stream, player->data, 0x120);
		stream_write_bit(stream, TEST_FIELD_BIT(player->has_property_update));
		if (player->has_property_update)
		{
			stream_write_bit(stream, TEST_FIELD_BIT(player->has_valid_properties));
			stream_write_bit(stream, TEST_FIELD_BIT(player->has_names));
			if (player->has_names)
			{
				long j;
				word *words;
				for (j = 0, words = player->words1; j < 16; j++, words++)
				{
					word value = *words;
					bitstream_write_number(stream, value, 16);
					if (value == 0)
						break;
				}
				for (j = 0, words = player->words2; j < 32; j++, words++)
				{
					word value = *words;
					bitstream_write_number(stream, value, 16);
					if (value == 0)
						break;
				}
			}
			stream_write_bit(stream, TEST_FIELD_BIT(player->has_map_status));
			if (player->has_map_status)
			{
				stream_write_checked(stream, player->map_load_status, 3);
				stream_write_checked(stream, player->map_load_percent, 7);
			}
			stream_write_bit(stream, TEST_FIELD_BIT(player->has_network_quality));
			if (player->has_network_quality)
			{
				bitstream_write_buffer(stream, &player->downstream_bandwidth, 0x20);
				bitstream_write_buffer(stream, &player->estimated_bandwidth, 0x20);
				stream_write_checked(stream, player->address_translation_mode, 2);
				stream_write_checked(stream, player->reachable_member_mask, 16);
				stream_write_checked(stream, player->minimum_latency, 11);
				stream_write_checked(stream, player->average_latency, 11);
				stream_write_checked(stream, player->maximum_latency, 11);
			}
			stream_write_bit(stream, TEST_FIELD_BIT(player->has_hopper_map_status));
			if (player->has_hopper_map_status)
			{
				long j;
				for (j = 0; j < 16; j++)
					stream_write_checked(stream, player->values[0][j], 2);
			}
			stream_write_bit(stream, TEST_FIELD_BIT(player->has_round_status));
			if (player->has_round_status)
				stream_write_checked(stream, player->cell, 4);
		}
	}
	for (i = 0; i < message->entry_count; i++)
	{
		s_message_entry *entry = &message->entries[i];
		stream_write_checked(stream, entry->player_index, 4);
		stream_write_checked(stream, entry->kind, 2);
		if (entry->kind == 1)
		{
			bitstream_write_buffer(stream, entry->point, 0x60);
			stream_write_checked(stream, entry->member_index, 4);
			stream_write_checked(stream, entry->local_user_index, 2);
		}
		stream_write_bit(stream, TEST_FIELD_BIT(entry->flag));
		if (entry->flag)
		{
			stream_write_checked(stream, entry->controller_index, 2);
			player_properties_encode(stream, entry->properties[0]);
			player_properties_encode(stream, entry->properties[1]);
			bitstream_write_number(stream, entry->value, 0x20);
		}
	}
	/* A full roster or a change of leader includes the leader's member index. */
	stream_write_bit(stream, TEST_FIELD_BIT(message->flag));
	if (message->flag)
		stream_write_checked(stream, message->leader_index, 4);
}

/* Each member change needs an old or new index. A base version must precede the new version.
   network_session_handle_membership_update also checks that it matches the local roster. */
// @retail 0xae7f0
bool __stdcall message_membership_update_decode(s_bitstream *stream, long size, s_message_membership_update *message)
{
	long i;
	bool valid = true;
	bitstream_read_buffer(stream, message, 0x40);
	message->update_version = bitstream_read_number(stream, 0x20);
	if (bitstream_read_flag(stream))
		message->base_version = NONE;
	else
		message->base_version = bitstream_read_number(stream, 0x20);
	message->player_count = (short)bitstream_read_number(stream, 5);
	message->entry_count = (short)bitstream_read_number(stream, 5);
	if (message->player_count < 0 || message->player_count > 32 || message->entry_count < 0 || message->entry_count > 32)
		valid = false;
	else
	{
		for (i = 0; i < message->player_count; i++)
		{
			s_message_player *player = &message->players[i];
			if (bitstream_read_flag(stream))
			{
				player->previous_member_index = (short)bitstream_read_number(stream, 4);
				if (valid && player->previous_member_index >= 0 && player->previous_member_index < 16)
					valid = true;
				else
					valid = false;
			}
			else
				player->previous_member_index = -1;
			if (bitstream_read_flag(stream))
			{
				player->new_member_index = (short)bitstream_read_number(stream, 4);
				if (valid && player->new_member_index >= 0 && player->new_member_index < 16)
					valid = true;
				else
					valid = false;
			}
			else
				player->new_member_index = -1;
			if (valid && (player->previous_member_index != -1 || player->new_member_index != -1))
				valid = true;
			else
				valid = false;
			bitstream_read_buffer(stream, player->data, 0x120);
			player->has_property_update = bitstream_read_flag(stream);
			if (player->has_property_update)
			{
				player->has_valid_properties = bitstream_read_flag(stream);
				player->has_names = bitstream_read_flag(stream);
				if (player->has_names)
				{
					bitstream_read_wide_string(stream, player->words1, 16);
					bitstream_read_wide_string(stream, player->words2, 32);
				}
				player->has_map_status = bitstream_read_flag(stream);
				if (player->has_map_status)
				{
					player->map_load_status = bitstream_read_number(stream, 3);
					player->map_load_percent = bitstream_read_number(stream, 7);
					if (valid && player->map_load_status >= 0 && player->map_load_status < 5 && player->map_load_percent >= 0 && player->map_load_percent <= 100)
						valid = true;
					else
						valid = false;
				}
				player->has_network_quality = bitstream_read_flag(stream);
				if (player->has_network_quality)
				{
					bitstream_read_buffer(stream, &player->downstream_bandwidth, 0x20);
					bitstream_read_buffer(stream, &player->estimated_bandwidth, 0x20);
					player->address_translation_mode = bitstream_read_number(stream, 2);
					player->reachable_member_mask = bitstream_read_number(stream, 16);
					player->minimum_latency = bitstream_read_number(stream, 11);
					player->average_latency = bitstream_read_number(stream, 11);
					player->maximum_latency = bitstream_read_number(stream, 11);
					if (valid && player->minimum_latency >= 0 && player->minimum_latency <= 2000 && player->average_latency >= 0 && player->average_latency <= 2000 && player->maximum_latency >= 0 && player->maximum_latency <= 2000)
						valid = true;
					else
						valid = false;
				}
				player->has_hopper_map_status = bitstream_read_flag(stream);
				if (player->has_hopper_map_status)
				{
					long j;
					for (j = 0; j < 16; j++)
						player->values[0][j] = bitstream_read_number(stream, 2);
					for (j = 0; j < 4; j++)
					{
						long k;
						for (k = 0; k < 4; k++)
						{
							if (valid && player->values[j][k] >= 0 && player->values[j][k] < 4)
								valid = true;
							else
								valid = false;
						}
					}
				}
				player->has_round_status = stream_read_bit(stream);
				if (player->has_round_status)
				{
					player->cell = bitstream_read_number(stream, 4);
					if (valid && player->cell >= 0 && player->cell < 9)
						valid = true;
					else
						valid = false;
				}
			}
		}
		for (i = 0; i < message->entry_count; i++)
		{
			s_message_entry *entry = &message->entries[i];
			entry->player_index = (short)bitstream_read_number(stream, 4);
			entry->kind = (short)bitstream_read_number(stream, 2);
			if (valid && entry->player_index >= 0 && entry->player_index < 16 && entry->kind >= 0 && entry->kind < 3)
				valid = true;
			else
				valid = false;
			if (entry->kind == 1)
			{
				bitstream_read_buffer(stream, entry->point, 0x60);
				entry->member_index = (short)bitstream_read_number(stream, 4);
				entry->local_user_index = (short)bitstream_read_number(stream, 2);
				if (valid && entry->member_index >= 0 && entry->member_index < 16 && entry->local_user_index >= 0 && entry->local_user_index < 4)
					valid = true;
				else
					valid = false;
			}
			entry->flag = stream_read_bit(stream);
			if (entry->flag)
			{
				entry->controller_index = bitstream_read_number(stream, 2);
				bool ok = valid && entry->controller_index >= 0 && entry->controller_index < 4;
				byte first = player_properties_decode(stream, entry->properties[0]);
				ok = ok && first;
				byte second = player_properties_decode(stream, entry->properties[1]);
				valid = ok && second;
				entry->value = bitstream_read_number(stream, 0x20);
			}
		}
	}
	bool tail_flag = stream_read_bit(stream);
	/* The pointer is read again to match the original code. */
	message = *(s_message_membership_update *volatile *)&message;
	message->flag = tail_flag;
	if (message->flag)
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
	for (i = 0, words = message->words1; i < 16; i++, words++)
	{
		word wide_char_unit = *words;
		bitstream_write_number(stream, wide_char_unit, 16);
		if (wide_char_unit == 0)
			break;
	}
	for (i = 0, words = message->words2; i < 32; i++, words++)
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
	read_word_string(stream, message->words1, 16);
	read_word_string(stream, message->words2, 32);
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
	bitstream_write_buffer(stream, message->point, 0x60);
	stream_write_checked(stream, message->controller_index, 2);
	player_properties_encode(stream, message->properties);
	bitstream_write_number(stream, message->value, 0x20);
}

// @retail 0xaf320
bool __stdcall message_player_add_decode(s_bitstream *stream, long size, s_message_player_add *message)
{
	bitstream_read_buffer(stream, message, 0x40);
	message->index = bitstream_read_number(stream, 2);
	bitstream_read_buffer(stream, message->point, 0x60);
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
	bitstream_write_buffer(stream, message->point, 0x60);
}

// @retail 0xaf430
bool __stdcall message_player_refuse_decode(s_bitstream *stream, long size, s_message_player_refuse *message)
{
	bitstream_read_buffer(stream, message, 0x40);
	message->index = bitstream_read_number(stream, 2);
	bitstream_read_buffer(stream, message->point, 0x60);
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
