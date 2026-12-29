// Checks that a reply to the game browser fills the rest of the player name field with zeros after the UTF-8 name.

#include "../../../src/network/network_session_description.cpp"
#include "../../../src/base/utf8_string.cpp"
#include "../../../src/base/unicode_strings.cpp"
#include "check.h"

static char sent[k_description_name_bytes];

void bitstream_write_number(s_bitstream *, dword, long) {}
void player_appearance_encode(s_bitstream *, const s_player_appearance *) {}
void bitstream_write_buffer(s_bitstream *, const void *data, long bits)
{
	/* The player's name follows the session name and replaces it here. */
	if (bits == k_description_name_bytes * k_stream_bits_per_byte)
		memcpy(sent, data, sizeof(sent));
}

static void port_test(void)
{
	static s_session_description description;
	s_bitstream stream = {};
	char const expected[k_description_name_bytes] = "abcd";

	description.player_count = 1;
	/* Leave nonzero bytes after the UTF-16 terminator so a copy of the unused space is visible. */
	memset(description.player_names[0], 0x55, sizeof(description.player_names[0]));
	memcpy(description.player_names[0], L"abcd", sizeof(L"abcd"));
	session_description_encode(&stream, &description);
	port_check(!memcmp(sent, expected, sizeof(sent)), "only the UTF-8 name and zeros");
}
