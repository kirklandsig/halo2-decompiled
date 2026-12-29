// @flags /O2 /Gr
/* Writes and reads the messages with which the simulation of a network game keeps its machines in step: establishing a
   view, running a synchronous game and reporting the results of a match. There is also a test message, which the
   receiver ignores. A view is what one machine knows of another (c_simulation_view). In a synchronous game the host sends
   tick updates with the player actions available for each tick. The running flag stays on the host, so the updates
   do not advance the client's game.
   Start at network_message_types_register_synchronous, which lists the messages of such a game. The registration functions
   add message types to the table of the network, and c_session_message_dispatcher takes each received message but the test
   message to the function that acts on it. Each encode writes what its decode reads, and a decode returns false for a
   message that is invalid or cut short. The match results message is registered in network_startup_steps.cpp
   (network_message_types_register_game_results). */

#include "base_definitions.h"
#include "bitstream.h"
#include "network_message_types.h"
#include "simulation_message_codecs.h"
#include "simulation_update_encoding.h"
#include "layout_checks.h"
#include "simulation_message_records.h"
#include "simulation_event_dispatch_and_controls.h"
#include "network_connection_messages.h"

// The widths in bits of the fields of the messages, and the limits that their decoders check.
enum
{
	k_view_state_bits = 3,
	k_view_state_count = _view_synchronized + 1,
	k_player_key_bits = (long)sizeof(t_player_key) * k_stream_bits_per_byte,
	k_chunk_offset_bits = 23,
	k_chunk_size_bits = 13,
	k_test_number_bits = 16,
	k_variable_size_message = 1,
	k_fixed_size_message = 0,
	k_maximum_message_size = 0xffff
};

enum { k_gamestate_header_size = (long)offsetof(s_synchronous_gamestate_message, payload) };

// One tick from the host. simulation_update_encoding.cpp writes and reads the s_simulation_block_data in it.
struct s_synchronous_update_message
{
	byte tick[sizeof(s_simulation_block_data)];
};
CHECK_SIZE(s_synchronous_update_message, 0x4048);

// A change in the results of the match, from the host. The sequence counts the changes within one establishment of the
// view. The codec copies the bits of the signed numbers in s_simulation_results_update_message as two unsigned words.
struct s_game_results_message
{
	dword view_id;
	dword sequence;
	s_game_results_update update;
};
CHECK_SIZE(s_game_results_message, k_game_results_message_size);

// A bit and a number that tell nothing about the game. The dispatcher ignores the message after decoding it.
struct s_test_message
{
	bool test_bit;
	byte unknown01[3];
	long test_number;
};
CHECK_SIZE(s_test_message, 8);

// Writes how far this machine has come in establishing the view, with the ID that the host assigned to it if there is one.
// @retail 0xb2440
void __stdcall message_view_establishment_encode(s_bitstream *stream, long size, s_simulation_view_establishment *message)
{
	stream_write_checked(stream, message->state, k_view_state_bits);
	stream_write_bit(stream, message->id != NONE);
	if (message->id != NONE)
		bitstream_write_number(stream, message->id, k_long_bits);
}

// Reads the other machine's view state and returns true if the message is complete,
// the state is in range and the ID is NONE or nonnegative.
// @retail 0xb24e0
bool __stdcall message_view_establishment_decode(s_bitstream *stream, long size, s_simulation_view_establishment *message)
{
	message->state = bitstream_read_number(stream, k_view_state_bits);
	if (bitstream_read_flag(stream))
		message->id = bitstream_read_number(stream, k_long_bits);
	else
		message->id = NONE;
	if (!stream_overflowed(stream) && message->state >= _view_inactive && message->state < k_view_state_count &&
		(message->id == NONE || message->id >= 0))
		return true;
	return false;
}

// Writes which players the client knows: the player mask, the mask of those still in the game and the key of each player
// in the player mask.
// @retail 0xb2550
void __stdcall message_player_acknowledge_encode(s_bitstream *stream, long size, s_player_acknowledge_message *message)
{
	stream_write_checked(stream, message->player_mask, MAXIMUM_PLAYERS_PER_SESSION);
	stream_write_checked(stream, message->in_game_mask, MAXIMUM_PLAYERS_PER_SESSION);
	for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
	{
		if (message->player_mask & (1 << i))
			bitstream_write_buffer(stream, message->keys[i], k_player_key_bits);
	}
}

// Reads which players the client knows and returns true if the message is complete
// and every player still in the game (in_game_mask) is also in the player mask.
// @retail 0xb2600
bool __stdcall message_player_acknowledge_decode(s_bitstream *stream, long size, s_player_acknowledge_message *message)
{
	message->player_mask = bitstream_read_number(stream, MAXIMUM_PLAYERS_PER_SESSION);
	message->in_game_mask = bitstream_read_number(stream, MAXIMUM_PLAYERS_PER_SESSION);
	for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
	{
		if (message->player_mask & (1 << i))
			bitstream_read_buffer(stream, message->keys[i], k_player_key_bits);
	}
	if (!stream_overflowed(stream) && (message->in_game_mask & ~message->player_mask) == 0)
		return true;
	return false;
}

// Registers the messages that set up a view: how far each side has come, and which players the client knows.
// @retail 0xb2680
void network_message_types_register_view_establishment(c_network_message_type_table *collection)
{
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_view_establishment, "view-establishment",
		(long)sizeof(s_simulation_view_establishment), message_view_establishment_encode, message_view_establishment_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_player_acknowledge, "player-acknowledge",
		(long)sizeof(s_player_acknowledge_message), message_player_acknowledge_encode, message_player_acknowledge_decode);
}

// Writes one tick of a synchronous game.
// @retail 0xb2710
void __stdcall message_synchronous_update_encode(s_bitstream *stream, long size, s_synchronous_update_message *message)
{
	simulation_update_encode(stream, message);
}

// Reads one tick of a synchronous game and returns true if the tick decodes and the stream does not overflow.
// @retail 0xb2730
bool __stdcall message_synchronous_update_decode(s_bitstream *stream, long size, s_synchronous_update_message *message)
{
	bool result = simulation_update_decode(stream, message);
	if (!stream_overflowed(stream) && result)
		return true;
	return false;
}

// Returns true if the player masks match and every selected action is within tolerance.
// The comparison ignores buttons. For each action within tolerance before the first mismatch,
// it copies angles, movement, trigger pressures and targeting scores from the source to the destination.
// The message table stores this function as compare, which nothing in the game's source calls.
// @retail 0xb2770
bool __stdcall message_synchronous_update_compare(long size, s_synchronous_update_message *source,
	s_synchronous_update_message *destination)
{
	return simulation_update_actions_are_close(source, destination);
}

// Writes what a client sends to the host: the actions of its local users in the mask and the last host tick that it has
// applied. action_sequence advances with every message, while the acknowledged tick can stay the same. That tick is sent
// plus one, so that zero stands for NONE.
// @retail 0xb2790
void __stdcall message_synchronous_actions_encode(s_bitstream *stream, long size, s_synchronous_actions_message *message)
{
	bitstream_write_number(stream, message->action_sequence, k_long_bits);
	bitstream_write_number(stream, message->acknowledged_update + 1, k_long_bits);
	stream_write_bit(stream, message->is_out_of_sync);
	stream_write_checked(stream, message->user_mask, MAXIMUM_PLAYERS_PER_MACHINE);
	for (long i = 0; i < MAXIMUM_PLAYERS_PER_MACHINE; i++)
	{
		if (message->user_mask & (1 << i))
			player_action_encode(stream, &message->actions[i]);
	}
}

// Reads the client's actions and returns true if the message is complete, all selected actions decode,
// the sequence is nonnegative and the last tick applied is NONE or nonnegative.
// Zero represents NONE for that tick in the packet. A failed action stops decoding later players.
// @retail 0xb2860
bool __stdcall message_synchronous_actions_decode(s_bitstream *stream, long size, s_synchronous_actions_message *message)
{
	bool result = true;
	message->action_sequence = bitstream_read_number(stream, k_long_bits);
	message->acknowledged_update = bitstream_read_number(stream, k_long_bits) - 1;
	message->is_out_of_sync = bitstream_read_flag(stream);
	message->user_mask = bitstream_read_number(stream, MAXIMUM_PLAYERS_PER_MACHINE);
	for (long i = 0; i < MAXIMUM_PLAYERS_PER_MACHINE; i++)
	{
		if (message->user_mask & (1 << i))
			result = result && player_action_decode(stream, &message->actions[i]);
	}
	if (result && !stream_overflowed(stream) && message->action_sequence >= 0 && message->acknowledged_update >= NONE)
		return true;
	return false;
}

// Returns true if the local user masks match and every selected action is within tolerance.
// The comparison ignores the sequence, acknowledgment and sync flag.
// With equal masks, player_action_copy_if_close copies the compared fields from the source to
// the destination for each action within tolerance up to the first mismatch.
// The message table stores this function as compare too, and nothing in the game's source calls it.
// @retail 0xb2920
bool __stdcall message_synchronous_actions_compare(long size, s_synchronous_actions_message *source,
	s_synchronous_actions_message *destination)
{
	bool result = true;
	if (source->user_mask == destination->user_mask)
	{
		for (long i = 0; i < MAXIMUM_PLAYERS_PER_MACHINE; i++)
		{
			if (source->user_mask & (1 << i))
				result = result && player_action_copy_if_close(&source->actions[i], &destination->actions[i]);
		}
	}
	else
		result = false;
	return result;
}

// Writes the number of the first tick after the saved game that the host is about to send to a joining client.
// @retail 0xb2980
void __stdcall message_synchronous_join_encode(s_bitstream *stream, long size, s_synchronous_join_message *message)
{
	bitstream_write_number(stream, message->starting_update_number, k_long_bits);
}

// Reads the first tick number after the saved game and returns true if the number is complete and nonnegative.
// @retail 0xb29a0
bool __stdcall message_synchronous_join_decode(s_bitstream *stream, long size, s_synchronous_join_message *message)
{
	message->starting_update_number = bitstream_read_number(stream, k_long_bits);
	if (!stream_overflowed(stream) && message->starting_update_number >= 0)
		return true;
	return false;
}

// Writes a piece of the compressed saved game for a joining client: where it belongs, its size and its bytes.
// @retail 0xb29e0
void __stdcall message_synchronous_gamestate_encode(s_bitstream *stream, long size, s_synchronous_gamestate_message *message)
{
	byte *payload = message->payload;
	stream_write_checked(stream, message->offset, k_chunk_offset_bits);
	stream_write_checked(stream, message->size, k_chunk_size_bits);
	if (message->size > 0)
		bitstream_write_buffer(stream, payload, message->size * k_stream_bits_per_byte);
}

// Reads a piece of the compressed saved game and returns true if the message is complete,
// the offset and size are in range and the payload fills the space after those two fields.
// A size of zero ends the transfer. The offset then gives the total compressed size.
// @retail 0xb2a90
bool __stdcall message_synchronous_gamestate_decode(s_bitstream *stream, long message_size_bytes, s_synchronous_gamestate_message *message)
{
	byte *payload = message->payload;
	message->offset = bitstream_read_number(stream, k_chunk_offset_bits);
	message->size = bitstream_read_number(stream, k_chunk_size_bits);
	bool valid = !stream_overflowed(stream) && message->offset >= 0 && message->size >= 0 &&
		message->size <= k_maximum_message_size && message_size_bytes == message->size + k_gamestate_header_size;
	if (valid && message->size > 0)
	{
		bitstream_read_buffer(stream, payload, message->size * k_stream_bits_per_byte);
		if (stream_overflowed(stream))
			valid = false;
		else
			valid = true;
	}
	return valid;
}

// Registers the messages of a synchronous game: ticks from the host, actions from the clients, and the two that carry the
// saved game to a joining client. Only the saved game's pieces vary in size.
// @retail 0xb2b30
void network_message_types_register_synchronous(c_network_message_type_table *collection)
{
	collection->network_message_set_definition(_network_message_type_synchronous_update, "synchronous-update",
		k_fixed_size_message, (long)sizeof(s_synchronous_update_message), (long)sizeof(s_synchronous_update_message),
		(t_message_encode)message_synchronous_update_encode, (t_message_decode)message_synchronous_update_decode,
		(t_message_compare)message_synchronous_update_compare);
	collection->network_message_set_definition(_network_message_type_synchronous_actions, "synchronous-actions",
		k_fixed_size_message, (long)sizeof(s_synchronous_actions_message), (long)sizeof(s_synchronous_actions_message),
		(t_message_encode)message_synchronous_actions_encode, (t_message_decode)message_synchronous_actions_decode,
		(t_message_compare)message_synchronous_actions_compare);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_synchronous_join, "synchronous-join",
		(long)sizeof(s_synchronous_join_message), message_synchronous_join_encode, message_synchronous_join_decode);
	collection->network_message_set_definition(_network_message_type_synchronous_gamestate, "synchronous-gamestate",
		k_variable_size_message, k_gamestate_header_size, k_maximum_message_size,
		(t_message_encode)message_synchronous_gamestate_encode, (t_message_decode)message_synchronous_gamestate_decode, NULL);
}

// Writes a change in the results of the match, after the view's ID and the sequence number.
// @retail 0xb2c50
void __stdcall message_game_results_encode(s_bitstream *stream, long size, s_game_results_message *message)
{
	bitstream_write_buffer(stream, &message->view_id, k_long_bits);
	bitstream_write_buffer(stream, &message->sequence, k_long_bits);
	game_results_update_encode(stream, &message->update);
}

// Reads the view ID and sequence number and returns true if the match results update decodes successfully.
// @retail 0xb2c80
bool __stdcall message_game_results_decode(s_bitstream *stream, long size, s_game_results_message *message)
{
	bitstream_read_buffer(stream, &message->view_id, k_long_bits);
	bitstream_read_buffer(stream, &message->sequence, k_long_bits);
	if (game_results_update_decode(stream, &message->update))
		return true;
	return false;
}

// Writes the bit and the number of the test message.
// @retail 0xb2d10
void __stdcall message_test_encode(s_bitstream *stream, long size, s_test_message *message)
{
	stream_write_bit(stream, message->test_bit);
	stream_write_checked(stream, message->test_number, k_test_number_bits);
}

// Reads the test bit and number and returns true if the stream contains both fields.
// @retail 0xb2da0
bool __stdcall message_test_decode(s_bitstream *stream, long size, s_test_message *message)
{
	message->test_bit = bitstream_read_flag(stream);
	message->test_number = bitstream_read_number(stream, k_test_number_bits);
	bool ok = !stream_overflowed(stream);
	return ok;
}

// Registers the test message. Declared noinline to match the original's code.
__declspec(noinline) void network_message_types_register_test(c_network_message_type_table *collection);

// Registers the test message.
// @retail 0xb2de0
void network_message_types_register_test(c_network_message_type_table *collection)
{
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_test, "test",
		(long)sizeof(s_test_message), message_test_encode, message_test_decode);
}
