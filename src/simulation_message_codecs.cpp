// @flags /O2 /Gr
/* These codecs write and read messages for establishing a view, running a synchronous game,
   reporting game results and testing the connection. The registration functions add message types
   to the table. c_session_message_dispatcher forwards received messages except the test message. */

#include "base_definitions.h"
#include "bitstream.h"
#include "network_message_types.h"
#include "simulation_message_codecs.h"
#include "simulation_update_encoding.h"
#include "layout_checks.h"
#include "simulation_view_records.h"
#include "simulation_event_dispatch_and_controls.h"
#include "network_connection_messages.h"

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

// The two machines agree on an ID when they establish the view.
struct s_view_establishment_message
{
	long state;
	long id;
};
CHECK_SIZE(s_view_establishment_message, 8);

// Only players known to the sender have keys. The valid mask marks those in the game.
struct s_player_acknowledge_message
{
	dword player_mask;
	dword valid_mask;
	t_player_key keys[MAXIMUM_PLAYERS_PER_SESSION];
};
CHECK_SIZE(s_player_acknowledge_message, 0xc8);

// The client acknowledges the last host tick it applied. Later ticks may still be in its queue.
struct s_synchronous_actions_message
{
	long action_sequence;
	long acknowledged_update;
	bool is_out_of_sync;
	byte unknown09[3];
	dword controller_mask;
	s_player_action actions[MAXIMUM_PLAYERS_PER_MACHINE];
};
CHECK_SIZE(s_synchronous_actions_message, 0x180);

struct s_synchronous_join_message
{
	long starting_update_number;
};
CHECK_SIZE(s_synchronous_join_message, 4);

// A zero size ends the transfer. The offset then gives the total compressed size.
struct s_synchronous_gamestate_message
{
	long offset;
	long size;
	byte payload[1];
};
CHECK_OFFSET(s_synchronous_gamestate_message, payload, 8);
enum { k_gamestate_header_size = (long)offsetof(s_synchronous_gamestate_message, payload) };

struct s_synchronous_update_message
{
	byte tick[sizeof(s_simulation_block_data)];
};
CHECK_SIZE(s_synchronous_update_message, 0x4048);

// The sequence counts changes to the results within one establishment of the view.
struct s_game_results_message
{
	dword id;
	dword sequence;
	s_game_results_update update;
};
CHECK_SIZE(s_game_results_message, 0x4fb8);

// The dispatcher ignores the test message after decoding it.
struct s_test_message
{
	bool test_bit;
	byte unknown01[3];
	long test_number;
};
CHECK_SIZE(s_test_message, 8);

// @retail 0xb2440
void __stdcall message_view_establishment_encode(s_bitstream *stream, long size, s_view_establishment_message *message)
{
	stream_write_checked(stream, message->state, k_view_state_bits);
	stream_write_bit(stream, message->id != NONE);
	if (message->id != NONE)
		bitstream_write_number(stream, message->id, k_long_bits);
}

// @retail 0xb24e0
bool __stdcall message_view_establishment_decode(s_bitstream *stream, long size, s_view_establishment_message *message)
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

// Omit keys for empty player slots.
// @retail 0xb2550
void __stdcall message_player_acknowledge_encode(s_bitstream *stream, long size, s_player_acknowledge_message *message)
{
	stream_write_checked(stream, message->player_mask, MAXIMUM_PLAYERS_PER_SESSION);
	stream_write_checked(stream, message->valid_mask, MAXIMUM_PLAYERS_PER_SESSION);
	for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
	{
		if (message->player_mask & (1 << i))
			bitstream_write_buffer(stream, message->keys[i], k_player_key_bits);
	}
}

// Rejects a message that acknowledges a player who is not in the mask.
// @retail 0xb2600
bool __stdcall message_player_acknowledge_decode(s_bitstream *stream, long size, s_player_acknowledge_message *message)
{
	message->player_mask = bitstream_read_number(stream, MAXIMUM_PLAYERS_PER_SESSION);
	message->valid_mask = bitstream_read_number(stream, MAXIMUM_PLAYERS_PER_SESSION);
	for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
	{
		if (message->player_mask & (1 << i))
			bitstream_read_buffer(stream, message->keys[i], k_player_key_bits);
	}
	if (!stream_overflowed(stream) && (message->valid_mask & ~message->player_mask) == 0)
		return true;
	return false;
}

// @retail 0xb2680
void network_message_types_register_view_establishment(c_network_message_type_table *collection)
{
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_view_establishment, "view-establishment",
		(long)sizeof(s_view_establishment_message), message_view_establishment_encode, message_view_establishment_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_player_acknowledge, "player-acknowledge",
		(long)sizeof(s_player_acknowledge_message), message_player_acknowledge_encode, message_player_acknowledge_decode);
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
// copies angles, movement, trigger pressures and targeting scores from the source to the destination. It ignores buttons.
// @retail 0xb2770
bool __stdcall message_synchronous_update_compare(long size, s_synchronous_update_message *source,
	s_synchronous_update_message *destination)
{
	return simulation_update_actions_are_close(source, destination);
}

// Only the actions of the players in the mask are written.
// @retail 0xb2790
void __stdcall message_synchronous_actions_encode(s_bitstream *stream, long size, s_synchronous_actions_message *message)
{
	bitstream_write_number(stream, message->action_sequence, k_long_bits);
	bitstream_write_number(stream, message->acknowledged_update + 1, k_long_bits);
	stream_write_bit(stream, message->is_out_of_sync);
	stream_write_checked(stream, message->controller_mask, MAXIMUM_PLAYERS_PER_MACHINE);
	for (long i = 0; i < MAXIMUM_PLAYERS_PER_MACHINE; i++)
	{
		if (message->controller_mask & (1 << i))
			player_action_encode(stream, &message->actions[i]);
	}
}

// Zero represents NONE for the last applied update. A failed action stops decoding later players.
// @retail 0xb2860
bool __stdcall message_synchronous_actions_decode(s_bitstream *stream, long size, s_synchronous_actions_message *message)
{
	bool result = true;
	message->action_sequence = bitstream_read_number(stream, k_long_bits);
	message->acknowledged_update = bitstream_read_number(stream, k_long_bits) - 1;
	message->is_out_of_sync = bitstream_read_flag(stream);
	message->controller_mask = bitstream_read_number(stream, MAXIMUM_PLAYERS_PER_MACHINE);
	for (long i = 0; i < MAXIMUM_PLAYERS_PER_MACHINE; i++)
	{
		if (message->controller_mask & (1 << i))
			result = result && player_action_decode(stream, &message->actions[i]);
	}
	if (result && !stream_overflowed(stream) && message->action_sequence >= 0 && message->acknowledged_update >= NONE)
		return true;
	return false;
}

// Require matching controller masks. Copy the eight fields checked by player_action_copy_if_close
// up to the first mismatching action. The sequence, acknowledgement and sync flag are ignored.
// @retail 0xb2920
bool __stdcall message_synchronous_actions_compare(long size, s_synchronous_actions_message *source,
	s_synchronous_actions_message *destination)
{
	bool result = true;
	if (source->controller_mask == destination->controller_mask)
	{
		for (long i = 0; i < MAXIMUM_PLAYERS_PER_MACHINE; i++)
		{
			if (source->controller_mask & (1 << i))
				result = result && player_action_copy_if_close(&source->actions[i], &destination->actions[i]);
		}
	}
	else
		result = false;
	return result;
}

// @retail 0xb2980
void __stdcall message_synchronous_join_encode(s_bitstream *stream, long size, s_synchronous_join_message *message)
{
	bitstream_write_number(stream, message->starting_update_number, k_long_bits);
}

// @retail 0xb29a0
bool __stdcall message_synchronous_join_decode(s_bitstream *stream, long size, s_synchronous_join_message *message)
{
	message->starting_update_number = bitstream_read_number(stream, k_long_bits);
	if (!stream_overflowed(stream) && message->starting_update_number >= 0)
		return true;
	return false;
}

// @retail 0xb29e0
void __stdcall message_synchronous_gamestate_encode(s_bitstream *stream, long size, s_synchronous_gamestate_message *message)
{
	byte *payload = message->payload;
	stream_write_checked(stream, message->offset, k_chunk_offset_bits);
	stream_write_checked(stream, message->size, k_chunk_size_bits);
	if (message->size > 0)
		bitstream_write_buffer(stream, payload, message->size * k_stream_bits_per_byte);
}

// Check that the payload fills the space after the offset and size.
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

// @retail 0xb2c50
void __stdcall message_game_results_encode(s_bitstream *stream, long size, s_game_results_message *message)
{
	bitstream_write_buffer(stream, &message->id, k_long_bits);
	bitstream_write_buffer(stream, &message->sequence, k_long_bits);
	game_results_update_encode(stream, &message->update);
}

// @retail 0xb2c80
bool __stdcall message_game_results_decode(s_bitstream *stream, long size, s_game_results_message *message)
{
	bitstream_read_buffer(stream, &message->id, k_long_bits);
	bitstream_read_buffer(stream, &message->sequence, k_long_bits);
	if (game_results_update_decode(stream, &message->update))
		return true;
	return false;
}

// @retail 0xb2d10
void __stdcall message_test_encode(s_bitstream *stream, long size, s_test_message *message)
{
	stream_write_bit(stream, message->test_bit);
	stream_write_checked(stream, message->test_number, k_test_number_bits);
}

// @retail 0xb2da0
bool __stdcall message_test_decode(s_bitstream *stream, long size, s_test_message *message)
{
	message->test_bit = bitstream_read_flag(stream);
	message->test_number = bitstream_read_number(stream, k_test_number_bits);
	bool ok = !stream_overflowed(stream);
	return ok;
}

// Registration must stay out of line.
__declspec(noinline) void network_message_types_register_test(c_network_message_type_table *collection);

// @retail 0xb2de0
void network_message_types_register_test(c_network_message_type_table *collection)
{
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_test, "test",
		(long)sizeof(s_test_message), message_test_encode, message_test_decode);
}
