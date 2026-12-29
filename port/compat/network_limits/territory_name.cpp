// Tests that the game looks up a name only for the eight territories that a level can have. The name stands in a line
// such as "Ann took the bridge". A message has four bits for the territory's number, so it can name index 14.
// @with src/base/unicode_strings.cpp

#include "../../../src/game_rules/hill_and_territories.cpp"
#include "limits.h"

enum { TERRITORY_STRING_LIST_INDEX = 9, ROOM = 64 };

s_loaded_scenario *g_scenario;
s_tag_instance *g_tag_instances;
s_tag_header_globals *g_globals_tag;

static long looked_up;
void __fastcall localized_text_copy(long, long, word *buffer)
{
	looked_up++;
	buffer[0] = 'x';
	buffer[1] = 0;
}

/* The number of letters that the name of a territory has. */
static long letters_of(short territory)
{
	static const wchar_t token[] = L"#territory_name";
	static c_territories_game_engine engine;
	static s_event event;
	static word text[ROOM];

	event.territory_index = territory;
	return engine.c_territories_game_engine::get_event_token_text(
		(long)token, NUMBEROF(token) - 1, (long)&event, (long)text, ROOM);
}

static void port_test(void)
{
	static s_loaded_scenario scenario;
	bool all_named = true;

	g_scenario = &scenario;
	scenario.territory_string_list_index = TERRITORY_STRING_LIST_INDEX;
	for (short i = 0; i < k_maximum_territories; i++)
		all_named = all_named && letters_of(i) == 1;
	limit_check(all_named && looked_up == k_maximum_territories, "each of the eight territories has a name");
	limit_check(letters_of(NONE) == 0, "no territory has none");
	looked_up = 0;
	/* The message stores the index plus one in four bits, so the last possible index is 14. */
	for (short i = k_maximum_territories; i < 15; i++)
		letters_of(i);
	limit_check(looked_up == 0, "nobody looks for the name of a ninth one");
}
