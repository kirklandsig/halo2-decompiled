// Tests that a message on the screen cuts off a player's name that has no end. A name has room for 32 letters with its
// end.

#include "../../../src/game_rules/game_engine_event_responses.cpp"
#include "limits.h"

s_record_pool *g_player_records;
void parse_text_substitutions(word *, long) {}

/* Returns how many letters the game puts into a text for a player whose name has this many letters. The player's record
   can be read no further than the end of the name's field. */
static long letters_shown(long letters)
{
	static s_record_pool players;
	static s_event_name_buffer text;
	unsigned char *record = memory_before_a_wall(offsetof(s_player_datum, name) + s_player_datum::k_name_capacity * sizeof(word));
	word *name = (word *)(record + offsetof(s_player_datum, name));
	long length = 0;

	for (long i = 0; i < letters; i++)
		name[i] = 'a';
	players.data = record;
	g_player_records = &players;
	memset(&text, 0xff, sizeof(text));
	text.game_engine_event_player_name(0);
	while (text.text[length])
		length++;
	return length;
}

static void port_test(void)
{
	limit_check(letters_shown(5) == 5 && letters_shown(0) == 0, "a name is shown as it is");
	limit_check(letters_shown(s_player_datum::k_name_capacity - 1) == s_player_datum::k_name_capacity - 1, "the longest one too");
	limit_check(letters_shown(s_player_datum::k_name_capacity) == s_player_datum::k_name_capacity, "one without an end is cut off there");
}
