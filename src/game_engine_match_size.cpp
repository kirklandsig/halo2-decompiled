// @flags /O2 /Gr
/* Tells whether a multiplayer match is large, so that the effects can leave out parts of objects. */

#include "base_definitions.h"
#include "globals.h"

/* the multiplayer globals, down to the flag that game_engine_tick_gameplay sets in each tick */
struct s_match_size_flags
{
	byte unknown00[0xc10];
	byte is_large_match : 1;
	byte : 7;
};

__declspec(noinline) bool game_engine_is_large_match(void);

// Returns whether the match had more than eight players in its last tick.
// @retail 0x163080
bool game_engine_is_large_match(void)
{
	bool result = false;

	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
		result = ((s_match_size_flags *)g_multiplayer_match_state)->is_large_match;
	return result;
}
