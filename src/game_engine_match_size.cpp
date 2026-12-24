// @flags /O2 /Gr
/* GAME_ENGINE_MATCH_SIZE.CPP: whether the game engine flag at +0xc10 of the
   multiplayer globals is set. */

#include "base_definitions.h"
#include "globals.h"

struct s_match_size_flags
{
	byte unknown00[0xc10];
	byte is_large_match : 1;
	byte : 7;
};

__declspec(noinline) bool game_engine_is_large_match(void);

// Returns whether the active game engine counted more than eight players in its last update.
// @retail 0x163080
bool game_engine_is_large_match(void)
{
	bool result = false;

	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
		result = ((s_match_size_flags *)g_multiplayer_match_state)->is_large_match;
	return result;
}
