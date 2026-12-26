// @flags /O2 /Gr
/* In a large multiplayer match, an object's tag can suppress the objects spawned by its effects. */

#include "base_definitions.h"
#include "globals.h"

// Keep this query out of line in effect creation.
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
