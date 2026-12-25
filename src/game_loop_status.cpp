// @flags /O2 /Ob1 /arch:SSE /Gr

#include "globals.h"
#include "game_loop_status.h"

// The main menu counts as a running game once its map starts.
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
