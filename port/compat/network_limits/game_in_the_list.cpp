// Tests that the game refuses a game's description if one of its names has no end. Anybody on the network can send a
// description while a player looks for a game. Its names lie in fields of 32 bytes and end with a zero.
// @with src/base/bitstream_reading_and_writing.cpp

#include "../../../src/network/network_session_description.cpp"
#include "../../../src/base/unicode_strings.cpp"
#include "limits.h"

/* Stands in for the game's conversion when the sender writes a name. It fills the field with 'a' and ends it with a zero.
   The name whose number is unended gets no zero. names counts the names written so far. */
static long unended, names;
void utf16_string_to_utf8_string(const word *, char *name, long size)
{
	memset(name, 'a', size);
	if (names++ != unended)
		name[size - 1] = 0;
}
void player_appearance_encode(s_bitstream *, const s_player_appearance *) {}
bool player_appearance_decode(s_bitstream *, s_player_appearance *appearance)
{
	memset(appearance, 0, sizeof(*appearance));
	return true;
}

/* Returns true if the game accepts the description and the second player's name starts with 'a'.
   Name 0 is the game's name. The players' names follow in order. The selected name lacks its final zero.
   NONE leaves all names terminated. */
static bool takes(long name_without_an_end)
{
	static byte packet[4096];
	static s_session_description sent, received;
	s_bitstream stream;

	unended = name_without_an_end;
	names = 0;
	sent.build = sent.compatible_build = NONE;
	sent.difficulty = NONE;
	sent.player_count = 2;
	memset(packet, 0, sizeof(packet));
	stream_set_buffer(&stream, packet, sizeof(packet));
	stream.mode = _bitstream_mode_writing;
	session_description_encode(&stream, &sent);
	bitstream_begin_reading(&stream);
	return session_description_decode(&stream, &received) && received.player_names[1][0] == 'a';
}

static void port_test(void)
{
	limit_check(takes(NONE), "a game whose names have an end is listed");
	limit_check(!takes(0), "one whose own name has none is not");
	limit_check(!takes(2), "nor one with such a player");
}
