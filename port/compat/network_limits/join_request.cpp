// Tests that the host's decoder rejects a join request for more than 16 players.
// Anyone on the network can send a request. Its player count can reach 31.
// @with src/base/bitstream_reading_and_writing.cpp

#include "../../../src/network/join_and_election_messages.cpp"
#include "limits.h"

/* Writes a join request and reads it back. Returns true if the game accepts the request and reads back
   the same player count. */
static bool takes(long count)
{
	static byte packet[4096];
	s_network_message_joining_request *message =
		(s_network_message_joining_request *)memory_before_a_wall(sizeof(s_network_message_joining_request));
	s_bitstream stream;

	memset(packet, 0, sizeof(packet));
	stream_set_buffer(&stream, packet, sizeof(packet));
	stream.mode = _bitstream_mode_writing;
	/* Leave the fields before the player count at zero. */
	stream.bit_position = k_message_identifier_bits + 2 * k_session_id_bits +
		sizeof(message->request.nonce) * k_stream_bits_per_byte + k_member_identity_bits;
	bitstream_write_number(&stream, count, k_session_count_bits);
	bitstream_begin_reading(&stream);
	return message_join_request_decode(&stream, sizeof(*message), message) && message->request.player_count == count;
}

static void port_test(void)
{
	limit_check(takes(1), "a request for one player is taken");
	limit_check(takes(16), "one for 16 players is taken");
	limit_check(!takes(17), "one for 17 is refused");
	limit_check(!takes(31), "one for 31 is refused");
}
