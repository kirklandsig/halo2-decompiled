// The texts of a match, such as "#cause_player killed #effect_player". The game puts in what a token stands for, and a
// level that somebody made can have texts that then come out longer than the 255 letters there is room for.
// @with src/game_engine_defaults.cpp

#include "../../../src/game_engine_event_responses.cpp"
#include "../../../include/multiplayer_mode_classes.h"
#include "../network_limits/limits.h"

enum { ROOM = k_engine_text_capacity };

s_record_pool *g_player_records;
s_local_player_assignments *g_local_player_assignments;
s_current_game *g_current_game;
s_multiplayer_match_state *g_multiplayer_match_state;
c_game_engine_interface *g_game_engine_table[k_match_engine_table_size];

static bool is_team_game;
bool __fastcall game_engine_is_team_game(void) { return is_team_game; }
void __fastcall parse_text_substitutions(word *, long) {}

/* The room for the text, and behind it letters that nobody may change. */
static word buffer[2 * ROOM];

/* The text that a level's text gives. Behind the level's text stands another one, as old texts do on the stack. */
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

/* Tells whether the last text ends in its room and left alone what stands behind it. */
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
	static c_game_engine engine;                /* a game type without tokens of its own */
	static s_multiplayer_match_state match;
	s_player_datum *players = (s_player_datum *)memory_before_a_wall(2 * sizeof(s_player_datum));

	g_player_records = (s_record_pool *)memory_before_a_wall(sizeof(s_record_pool));
	g_player_records->data = (byte *)players;
	wcsncpy(players[0].name, L"Ann", 32);
	wcsncpy(players[1].name, L"Bob", 32);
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

	for (long i = 0; i < ROOM - 1; i++)
		long_text[i] = 'a';
	limit_check(wcslen(text_of(long_text, &event)) == ROOM - 1 && stays_in_its_room(), "a text of 255 letters comes out whole");
	memcpy(long_text, L"#cause_player ", 14 * sizeof(wchar_t));
	limit_check(wcslen(text_of(long_text, &event)) == ROOM - 1 - 10 && stays_in_its_room(), "one with a short name as well");
	wcsncpy(players[0].name, L"a name of thirty-one letters...", 32);
	word const *text = text_of(long_text, &event);
	limit_check(stays_in_its_room(), "one that a longer name makes too long stays in its room");
	limit_check(wcslen(text) == ROOM - 1 && text[ROOM - 2] == 'a', "it is cut off behind the 255th letter");

	is_team_game = game.variant_flags.teams_enabled = true;
	limit_check(is(text_of(L"Others: #cause_team_opponent_score", NULL), L"Others: #cause_team_opponent_score"),
		"a text without an event leaves the token of one");
}
