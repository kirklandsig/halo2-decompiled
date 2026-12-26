// @flags /O2 /Ob1 /arch:SSE /Gr

#include "globals.h"
#include "game_loop_status.h"

// Tells whether a game is in progress. The main menu counts as a running game once its map starts.
// The function has a file apart from game_loop.cpp to match the original's code, which never inlines it.
// @retail 0x138800
bool game_loop_running()
{
	bool result = false;
	if (g_current_game && g_current_game->is_running)
	{
		result = true;
	}
	return result;
}
