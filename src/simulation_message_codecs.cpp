// @flags /O2 /Gr
/* These codecs write and read messages for establishing a view, running a synchronous game,
   reporting game results and testing the connection. The registration functions add message types
   to the table. c_session_message_dispatcher forwards received messages except the test message. */

#include "base_definitions.h"
#include "bitstream.h"
#include "network_message_types.h"
#include <stddef.h>
#include "simulation_message_codecs.h"
#include "simulation_update_encoding.h"

/* mode gives the state of the sender's view (0 to 5). value is its establishment number or NONE. */
struct s_view_establishment_message
{
	long mode;
	long value;
};
typedef char assert_view_establishment_message_size[(sizeof(s_view_establishment_message) == 8) ? 1 : -1];

/* mask has a bit for each player that the sender knows, acknowledged for those of them that are in the game.
   An entry is the key of a player. */
struct s_player_acknowledge_message
{
	dword mask;
	dword acknowledged;
	byte entries[16][12];
};
typedef char assert_player_acknowledge_message_size[(sizeof(s_player_acknowledge_message) == 0xc8) ? 1 : -1];

/* What the up to four local players of a client do. value counts these messages, optional_value is the last
   simulation update that the client has received, or NONE, and flag tells the host that the client is out of
   sync. */
struct s_synchronous_actions_message
{
	long value;
	long optional_value;
	bool flag;
	byte unknown09[3];
	dword mask;
	s_player_action actions[4];
};
typedef char assert_synchronous_actions_message_size[(sizeof(s_synchronous_actions_message) == 0x180) ? 1 : -1];

/* The host is about to send its game state to a client that joins. value is the number of the simulation
   update that follows this state. */
struct s_synchronous_join_message
{
	long value;
};
typedef char assert_synchronous_join_message_size[(sizeof(s_synchronous_join_message) == 4) ? 1 : -1];

/* Each piece of the compressed game state starts at byte offset value. The 13-bit size allows up to
   8191 bytes, though simulation_view_queue_game_state sends at most 1024 per piece. A zero size ends
   the transfer and value then gives the total compressed size. */
struct s_synchronous_gamestate_message
{
	long value;
	long size;
	byte data[1];
};
typedef char assert_synchronous_gamestate_message_data[(offsetof(s_synchronous_gamestate_message, data) == 8) ? 1 : -1];

/* simulation_update_encoding.cpp defines how the host sends one tick of the simulation. */
struct s_synchronous_update_message
{
	byte unknown00[0x4048];
};
typedef char assert_synchronous_update_message_size[(sizeof(s_synchronous_update_message) == 0x4048) ? 1 : -1];

/* The two words identify the view's establishment and the change to the game results. */
struct s_game_results_message
{
	dword words[2];
	byte results[0x4fb0];
};
typedef char assert_game_results_message_size[(sizeof(s_game_results_message) == 0x4fb8) ? 1 : -1];

struct s_test_message
{
	bool flag;
	byte unknown01[3];
	long value;
};
typedef char assert_test_message_size[(sizeof(s_test_message) == 8) ? 1 : -1];

// @retail 0xb2440
void __stdcall message_view_establishment_encode(s_bitstream *stream, long size, s_view_establishment_message *message)
{
	stream_write_checked(stream, message->mode, 3);
	stream_write_bit(stream, message->value != NONE);
	if (message->value != NONE)
		bitstream_write_number(stream, message->value, 32);
}

// @retail 0xb24e0
bool __stdcall message_view_establishment_decode(s_bitstream *stream, long size, s_view_establishment_message *message)
{
	message->mode = bitstream_read_number(stream, 3);
	if (bitstream_read_flag(stream))
		message->value = bitstream_read_number(stream, 32);
	else
		message->value = NONE;
	if (!stream_overflowed(stream) && message->mode >= 0 && message->mode < 6 && (message->value == NONE || message->value >= 0))
		return true;
	return false;
}

// Only the keys (0x60 bits each) of the players in the mask are written.
// @retail 0xb2550
void __stdcall message_player_acknowledge_encode(s_bitstream *stream, long size, s_player_acknowledge_message *message)
{
	stream_write_checked(stream, message->mask, 16);
	stream_write_checked(stream, message->acknowledged, 16);
	for (long i = 0; i < 16; i++)
	{
		if (message->mask & (1 << i))
			bitstream_write_buffer(stream, message->entries[i], 0x60);
	}
}

// Rejects a message that acknowledges a player who is not in the mask.
// @retail 0xb2600
bool __stdcall message_player_acknowledge_decode(s_bitstream *stream, long size, s_player_acknowledge_message *message)
{
	message->mask = bitstream_read_number(stream, 16);
	message->acknowledged = bitstream_read_number(stream, 16);
	for (long i = 0; i < 16; i++)
	{
		if (message->mask & (1 << i))
			bitstream_read_buffer(stream, message->entries[i], 0x60);
	}
	if (!stream_overflowed(stream) && (message->acknowledged & ~message->mask) == 0)
		return true;
	return false;
}

// @retail 0xb2680
void network_message_types_register_view_establishment(c_network_message_type_table *collection)
{
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_view_establishment, "view-establishment", 8, message_view_establishment_encode, message_view_establishment_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_player_acknowledge, "player-acknowledge", 0xc8, message_player_acknowledge_encode, message_player_acknowledge_decode);
}

// @retail 0xb2710
void __stdcall message_synchronous_update_encode(s_bitstream *stream, long size, s_synchronous_update_message *message)
{
	simulation_update_encode(stream, message);
}

// @retail 0xb2730
bool __stdcall message_synchronous_update_decode(s_bitstream *stream, long size, s_synchronous_update_message *message)
{
	bool result = simulation_update_decode(stream, message);
	if (!stream_overflowed(stream) && result)
		return true;
	return false;
}

// Requires matching player masks. For each matching action before the first mismatch, the comparison
// copies angles, movement, trigger pressures and targeting scores from a to b. It ignores buttons.
// @retail 0xb2770
bool __stdcall message_synchronous_update_compare(long size, s_synchronous_update_message *a, s_synchronous_update_message *b)
{
	return simulation_update_actions_are_close(a, b);
}

// Only the actions of the players in the mask are written.
// @retail 0xb2790
void __stdcall message_synchronous_actions_encode(s_bitstream *stream, long size, s_synchronous_actions_message *message)
{
	bitstream_write_number(stream, message->value, 32);
	bitstream_write_number(stream, message->optional_value + 1, 32);
	stream_write_bit(stream, message->flag);
	stream_write_checked(stream, message->mask, 4);
	for (long i = 0; i < 4; i++)
	{
		if (message->mask & (1 << i))
			player_action_encode(stream, &message->actions[i]);
	}
}

// Zero represents NONE for the last received update. A failed action stops decoding later players.
// @retail 0xb2860
bool __stdcall message_synchronous_actions_decode(s_bitstream *stream, long size, s_synchronous_actions_message *message)
{
	bool result = true;
	message->value = bitstream_read_number(stream, 32);
	message->optional_value = bitstream_read_number(stream, 32) - 1;
	message->flag = bitstream_read_flag(stream);
	message->mask = bitstream_read_number(stream, 4);
	for (long i = 0; i < 4; i++)
	{
		if (message->mask & (1 << i))
			result = result && player_action_decode(stream, &message->actions[i]);
	}
	if (result && !stream_overflowed(stream) && message->value >= 0 && message->optional_value >= NONE)
		return true;
	return false;
}

// Compares only the local player masks and the action fields checked by player_action_copy_if_close.
// With equal masks, each action within tolerance copies its compared values from a to b until one fails.
// @retail 0xb2920
bool __stdcall message_synchronous_actions_compare(long size, s_synchronous_actions_message *a, s_synchronous_actions_message *b)
{
	bool result = true;
	if (a->mask == b->mask)
	{
		for (long i = 0; i < 4; i++)
		{
			if (a->mask & (1 << i))
				result = result && player_action_copy_if_close(&a->actions[i], &b->actions[i]);
		}
	}
	else
		result = false;
	return result;
}

// @retail 0xb2980
void __stdcall message_synchronous_join_encode(s_bitstream *stream, long size, s_synchronous_join_message *message)
{
	bitstream_write_number(stream, message->value, 32);
}

// @retail 0xb29a0
bool __stdcall message_synchronous_join_decode(s_bitstream *stream, long size, s_synchronous_join_message *message)
{
	message->value = bitstream_read_number(stream, 32);
	if (!stream_overflowed(stream) && message->value >= 0)
		return true;
	return false;
}

// @retail 0xb29e0
void __stdcall message_synchronous_gamestate_encode(s_bitstream *stream, long size, s_synchronous_gamestate_message *message)
{
	byte *data = message->data;
	stream_write_checked(stream, message->value, 23);
	stream_write_checked(stream, message->size, 13);
	if (message->size > 0)
		bitstream_write_buffer(stream, data, message->size * 8);
}

// Rejects a message whose data does not fill the size that the message has in memory. The first 8 bytes are
// the value and the size.
// @retail 0xb2a90
bool __stdcall message_synchronous_gamestate_decode(s_bitstream *stream, long size, s_synchronous_gamestate_message *message)
{
	byte *data = message->data;
	message->value = bitstream_read_number(stream, 23);
	message->size = bitstream_read_number(stream, 13);
	bool valid = !stream_overflowed(stream) && message->value >= 0 && message->size >= 0 && message->size <= 0xffff && size == message->size + 8;
	if (valid && message->size > 0)
	{
		bitstream_read_buffer(stream, data, message->size * 8);
		if (stream_overflowed(stream))
			valid = false;
		else
			valid = true;
	}
	return valid;
}

// @retail 0xb2b30
void network_message_types_register_synchronous(c_network_message_type_table *collection)
{
	collection->network_message_set_definition(_network_message_type_synchronous_update, "synchronous-update", 0, 0x4048, 0x4048,
		(t_message_encode)message_synchronous_update_encode, (t_message_decode)message_synchronous_update_decode, (t_message_compare)message_synchronous_update_compare);
	collection->network_message_set_definition(_network_message_type_synchronous_actions, "synchronous-actions", 0, 0x180, 0x180,
		(t_message_encode)message_synchronous_actions_encode, (t_message_decode)message_synchronous_actions_decode, (t_message_compare)message_synchronous_actions_compare);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_synchronous_join, "synchronous-join", 4, message_synchronous_join_encode, message_synchronous_join_decode);
	collection->network_message_set_definition(_network_message_type_synchronous_gamestate, "synchronous-gamestate", 1, 8, 0xffff,
		(t_message_encode)message_synchronous_gamestate_encode, (t_message_decode)message_synchronous_gamestate_decode, NULL);
}

// @retail 0xb2c50
void __stdcall message_game_results_encode(s_bitstream *stream, long size, s_game_results_message *message)
{
	bitstream_write_buffer(stream, &message->words[0], 32);
	bitstream_write_buffer(stream, &message->words[1], 32);
	game_results_update_encode(stream, message->results);
}

// @retail 0xb2c80
bool __stdcall message_game_results_decode(s_bitstream *stream, long size, s_game_results_message *message)
{
	bitstream_read_buffer(stream, &message->words[0], 32);
	bitstream_read_buffer(stream, &message->words[1], 32);
	if (game_results_update_decode(stream, message->results))
		return true;
	return false;
}

// @retail 0xb2d10
void __stdcall message_test_encode(s_bitstream *stream, long size, s_test_message *message)
{
	stream_write_bit(stream, message->flag);
	stream_write_checked(stream, message->value, 16);
}

// @retail 0xb2da0
bool __stdcall message_test_decode(s_bitstream *stream, long size, s_test_message *message)
{
	message->flag = bitstream_read_flag(stream);
	message->value = bitstream_read_number(stream, 16);
	bool ok = !stream_overflowed(stream);
	return ok;
}

__declspec(noinline) void network_message_types_register_test(c_network_message_type_table *collection);

// @retail 0xb2de0
void network_message_types_register_test(c_network_message_type_table *collection)
{
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_test, "test", 8, message_test_encode, message_test_decode);
}
