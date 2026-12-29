// Tests that the game refuses the lists of a session's parties and players if either count is above 16. The host sends
// them with the settings of the session. Each of the two lists has room for 16, and their counts can say 31.
// @with src/base/bitstream_reading_and_writing.cpp

#include "../../../src/network/network_session_membership.cpp"
#include "limits.h"

byte g_network_empty_identifier[sizeof(XUID)];

/* Returns true if the game accepts the summary and reads both counts back unchanged.
   The readable memory ends immediately after the summary. */
static bool takes(long parties, long players)
{
	enum
	{
		CLAN_ID_FLAG_BITS = 1,
		BITS_PER_PARTY = (sizeof(s_session_id) + sizeof(long)) * k_stream_bits_per_byte + CLAN_ID_FLAG_BITS
	};
	static byte packet[4096];
	s_session_summary *summary = (s_session_summary *)memory_before_a_wall(sizeof(s_session_summary));
	s_bitstream stream;

	memset(packet, 0, sizeof(packet));
	stream_set_buffer(&stream, packet, sizeof(packet));
	stream.mode = _bitstream_mode_writing;
	bitstream_write_number(&stream, parties, k_session_count_bits);
	/* The cleared flag between the session ID and join time means no clan ID follows. */
	if (parties > 0)
		stream.bit_position += parties * BITS_PER_PARTY;
	bitstream_write_number(&stream, players, k_session_count_bits);
	bitstream_begin_reading(&stream);
	return session_summary_decode(&stream, summary) && summary->party_count == parties && summary->player_count == players;
}

static void port_test(void)
{
	limit_check(takes(1, 1), "a party with a player is taken");
	limit_check(takes(16, 16), "16 parties with 16 players are taken");
	limit_check(!takes(17, 1), "17 parties are refused");
	limit_check(!takes(1, 17), "17 players are refused");
	limit_check(!takes(31, 31), "31 of both are refused");
}
