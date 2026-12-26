// @flags /O2 /Gr
/* Tells whether a multiplayer match is large, so that the effects can leave out parts of objects. */

#include "base_definitions.h"
#include "globals.h"

// Keep this query out of line in the effect update.
__declspec(noinline) bool game_engine_is_large_match(void);

// Returns whether the match had more than eight players in its last tick.
// @retail 0x163080
bool game_engine_is_large_match(void)
{
	bool result = false;

	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
		result = g_multiplayer_match_state->is_large_match;
	return result;
}
