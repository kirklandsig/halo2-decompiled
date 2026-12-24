// @flags /O2 /Ob1 /arch:SSE /Gr
/* GAME_LOOP_STATUS.CPP: whether a game is in progress (g_current_game_options). Retail
   calls it out of line from every caller, so it has a file of its own built
   /Ob1, where LTCG doesn't inline it (the rest of the game's code is in
   game_loop.cpp). */

#include "base_definitions.h"
#include "globals.h"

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
