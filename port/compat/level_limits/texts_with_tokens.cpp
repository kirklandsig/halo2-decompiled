// Tests how the game replaces tokens in match messages such as "#cause_player killed #effect_player".
// A level can supply text that grows past 255 characters when the game inserts a name.
// The game must cut the result to 255 characters without writing past the buffer.
// @with src/game_rules/game_engine_defaults.cpp

#include "../../../src/game_rules/game_engine_event_responses.cpp"
#include "../../../include/game_rules/multiplayer_mode_classes.h"
#include "record_pools.h"

enum { ROOM = k_engine_text_capacity };

s_record_pool *g_player_records;
s_local_player_assignments *g_local_player_assignments;
s_current_game *g_current_game;
s_multiplayer_match_state *g_multiplayer_match_state;
c_game_engine_interface *g_game_engine_table[k_match_engine_table_size];

static bool is_team_game;
bool __fastcall game_engine_is_team_game(void) { return is_team_game; }
void __fastcall parse_text_substitutions(word *, long) {}

/* Space for the text followed by letters that must stay unchanged. */
static word buffer[2 * ROOM];

/* Returns the formatted text. The letters after the source simulate a second string on
   the stack. Those after the destination reveal writes past the end. */
static word const *text_of(wchar_t const *text, s_event *event)
{
	static word source[2 * ROOM];
	long const length = wcslen((word const *)text) + 1;

	for (long i = 0; i < 2 * ROOM; i++)
		source[i] = buffer[i] = i < 2 * ROOM - 1 ? 'z' : 0;
	memcpy(source, text, length * sizeof(word));
	game_engine_event_format_text(source, ROOM, buffer, event);
	return buffer;
}

/* Did the text end within its allotted space and leave the following letters intact? */
static bool stays_in_its_room(void)
{
	for (long i = ROOM; i < 2 * ROOM - 1; i++)
	{
		if (buffer[i] != 'z')
			return false;
	}
	return wcslen(buffer) < ROOM;
}

static bool is(word const *text, wchar_t const *wanted) { return !wcscmp(text, (word const *)wanted); }

static void port_test(void)
{
	static s_event event;
	static s_local_player_assignments assignments;
	static s_current_game game;
	static wchar_t long_text[ROOM];
	static wchar_t const short_name[] = L"Ann";
	static wchar_t const prefix[] = L"#cause_player ";
	long const letters_saved = NUMBEROF(L"#cause_player") - NUMBEROF(short_name);
	static c_game_engine engine;                /* a game type without tokens of its own */
	static s_multiplayer_match_state match;
	s_player_datum *players = (s_player_datum *)memory_before_a_wall(2 * sizeof(s_player_datum));

	g_player_records = pool_of(players);
	wcsncpy(players[0].name, short_name, s_player_datum::k_name_capacity);
	wcsncpy(players[1].name, L"Bob", s_player_datum::k_name_capacity);
	g_game_engine_table[0] = (c_game_engine_interface *)&engine;
	g_multiplayer_match_state = &match;
	g_local_player_assignments = &assignments;
	g_current_game = &game;
	event.cause_player_index = 0;
	event.effect_player_index = 1;
	event.cause_team = event.effect_team = NONE;

	limit_check(is(text_of(L"#cause_player killed #effect_player", &event), L"Ann killed Bob"), "names come in for their tokens");
	limit_check(is(text_of(L"The #effect_team flag", &event), L"The flag"), "a token without a text takes a letter with it");
	limit_check(is(text_of(L"A point for #effect_team", &event), L"A point for "), "at the end the text just ends");

	for (long i = 0; i < k_event_text_limit; i++)
		long_text[i] = 'a';
	limit_check(wcslen(text_of(long_text, &event)) == k_event_text_limit && stays_in_its_room(),
		"a text of 255 letters comes out whole");
	memcpy(long_text, prefix, (NUMBEROF(prefix) - 1) * sizeof(wchar_t));
	limit_check(wcslen(text_of(long_text, &event)) == k_event_text_limit - letters_saved && stays_in_its_room(),
		"one with a short name as well");
	wcsncpy(players[0].name, L"a name of thirty-one letters...", s_player_datum::k_name_capacity);
	word const *text = text_of(long_text, &event);
	limit_check(stays_in_its_room(), "one that a longer name makes too long stays in its room");
	limit_check(wcslen(text) == k_event_text_limit && text[k_event_text_limit - 1] == 'a',
		"the text is cut off after the 255th character");

	is_team_game = game.variant_flags.teams_enabled = true;
	limit_check(is(text_of(L"Others: #cause_team_opponent_score", NULL), L"Others: #cause_team_opponent_score"),
		"a text without an event leaves the token of one");
}
