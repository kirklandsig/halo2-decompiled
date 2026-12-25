// @flags /O2 /Ob1 /arch:SSE /Gr
/* Whether a game is in progress. The function has a file apart from game_loop.cpp to match the original's
   code, which never inlines it. */

#include "base_definitions.h"
#include "globals.h"
#include "game_loop_status.h"

// Tells whether a map has started and has not ended yet; the main menu runs as a game too.
// @retail 0x138800
bool game_loop_running()
{
	bool result = false;
	if (g_current_game_options && g_current_game_options->is_running)
	{
		result = true;
	}
	return result;
}
