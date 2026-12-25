// port/compat/console_results/names_for_the_browser.cpp: the reply to anybody on the network who looks for games has
// 32 bytes for each player's name (src/network_session_description.cpp). The console's code sends behind the end of a
// name what lay there.

#include "../../../src/network_session_description.cpp"
#include "../../../src/utf8_string.cpp"
#include "../../../src/unicode_strings.cpp"
#include "check.h"

static char sent[32];

void bitstream_write_number(s_bitstream *, dword, long) {}
void player_appearance_encode(s_bitstream *, const s_player_appearance *) {}
void bitstream_write_buffer(s_bitstream *, const void *data, long bits)
{
	if (bits == 256)
		memcpy(sent, data, sizeof(sent));
}

static void port_test(void)
{
	static s_session_description description;
	s_bitstream stream = {};
	char const expected[32] = "abcd";

	description.player_count = 1;
	memset(description.player_names[0], 0x55, sizeof(description.player_names[0]));
	memcpy(description.player_names[0], L"abcd", 10);
	session_description_encode(&stream, &description);
	port_check(!memcmp(sent, expected, sizeof(sent)), "only the UTF-8 name and zeros");
}
