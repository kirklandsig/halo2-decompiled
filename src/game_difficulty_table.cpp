// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "globals.h"

/* the globals of g_globals_tag, as 1e96a0 reads them: the table of reals at +0xfc
   has four columns per row */
struct s_game_difficulty_globals
{
	byte unknown00[0xf8];
	void *table_valid;
	real *table;
};

// Reads the requested row, clamping difficulty to the four columns, or returns one if the table is missing.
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
