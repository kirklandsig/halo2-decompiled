// @flags /O2 /arch:SSE /Gr
/* The difficulty table of the game's global settings: factors that make the game easier or harder, such as
   the time an actor waits before it fires. */

#include "base_definitions.h"
#include "globals.h"
#include "game_difficulty_table.h"

/* The part of g_globals_tag that holds the table: four numbers to a row, one for each difficulty. */
struct s_game_difficulty_globals
{
	byte unknown00[0xf8];
	void *table_valid;
	real *table;
};

// Returns the factor of a row for a difficulty (column, limited to 0 to 3), or 1 if there is no table. The
// row is not checked.
// @retail 0x1e96a0
real game_lookup_difficulty_modifier(short column, short row)
{
	s_game_difficulty_globals *globals = (s_game_difficulty_globals *)g_globals_tag;
	real result = 1.0f;

	if (globals && globals->table_valid && globals->table)
	{
		if (column < 0)
			column = 0;
		else if (column > 3)
			column = 3;
		result = globals->table[row * 4 + column];
	}
	return result;
}
