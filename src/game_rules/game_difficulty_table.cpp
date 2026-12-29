// @flags /O2 /arch:SSE /Gr
/* Looks up factors that make the game easier or harder, such as the time an actor waits before it fires.
   The table of the game's global settings has a row for each thing that changes and a column for each difficulty.
   game_get_campaign_modifier gives the factor of a row for everybody. game_get_allegiance_modifier also
   tells the player's friends from the enemies. */

#include "base_definitions.h"
#include "globals.h"
#include "game_loop.h"
#include "game_difficulty_table.h"
#include "ai_team_sides.h"
#include "slot_handler.h"

// Returns the factor of a row for a difficulty, or 1 if there is no table. column is the difficulty, limited to
// the range from Easy to Legendary. The row is not checked.
// @retail 0x1e96a0
real game_lookup_difficulty_modifier(short column, short row)
{
	s_tag_header_globals *globals = g_globals_tag;
	real result = 1.0f;

	if (globals && globals->difficulty_table_present && globals->difficulty_modifiers)
	{
		if (column < _game_difficulty_easy)
			column = _game_difficulty_easy;
		else if (column > _game_difficulty_legendary)
			column = _game_difficulty_legendary;
		result = globals->difficulty_modifiers[row * (long)k_game_difficulty_count + column];
	}
	return result;
}

enum
{
	k_difficulty_modifier_count = 35,
	k_first_friendly_modifier = 4
};

// Returns a row's factor for the selected difficulty in the campaign and for Normal elsewhere.
// @retail 0x1e9700
real game_get_campaign_modifier(short row)
{
	long difficulty = _game_difficulty_normal;

	if (g_current_game->game_mode == _game_mode_campaign_level)
		difficulty = g_current_game->difficulty;
	return game_lookup_difficulty_modifier(difficulty, row);
}

/* The row that a friendly team uses in place of each row, or -1 where it has none of its own.
   Rows 0 through 3 cover damage, body capacity, shield capacity and recharge.
   Rows 4 through 7 give the friendly factors in the same order.
   The files that read a later row name it themselves, such as k_burst_recovery_row in
   actor_firing_patterns.cpp. */
const unsigned short g_game_friendly_modifier_table[k_difficulty_modifier_count] =
{
	k_first_friendly_modifier, k_first_friendly_modifier + 1, k_first_friendly_modifier + 2, k_first_friendly_modifier + 3,
	-1, -1, -1, -1, -1, -1,
	-1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
	-1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
	-1, -1, -1, -1, -1
};

// Returns the difficulty factor for the requested row and team.
// Campaign enemies use the original row at the selected difficulty. Teams at peace with the player
// use their alternate row at that difficulty. Without an alternate they use the original row at Normal.
// Outside the campaign all teams use the original row at Normal.
// @retail 0x1e9720
real game_get_allegiance_modifier(short row, short team)
{
	short difficulty;
	if (g_current_game->game_mode == _game_mode_campaign_level)
		difficulty = g_current_game->difficulty;
	else
		difficulty = _game_difficulty_normal;
	if (g_current_game->game_mode == _game_mode_multiplayer)
	{
		difficulty = _game_difficulty_normal;
	}
	else if (g_current_game->game_mode == _game_mode_campaign_level && !team_is_enemy(k_ai_player_team, team))
	{
		// Both row indices stay 16 bits wide to match the original code.
		short alternate = g_game_friendly_modifier_table[(short)row];
		if ((short)alternate == NONE)
			difficulty = _game_difficulty_normal;
		else
			row = alternate;
	}
	return game_lookup_difficulty_modifier(difficulty, (short)row);
}
