// @flags /O2 /arch:SSE /Gr
/* The difficulty table of the game's global settings: factors that make the game easier or harder, such as
   the time an actor waits before it fires. */

#include "base_definitions.h"
#include "globals.h"
#include "game_loop.h"
#include "game_difficulty_table.h"

// Returns the factor of a row for a difficulty (column, limited to 0 to 3), or 1 if there is no table. The
// row is not checked.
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
