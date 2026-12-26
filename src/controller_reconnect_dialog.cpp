// @flags /O1 /Gr

#include "globals.h"
#include "controller_reconnect_dialog.h"
#include "cutscene_state.h"
#include "game_loop_status.h"

// A cutscene defers the prompt unless the main menu is running.
// @retail 0x2365f7
bool controller_reconnect_dialog_allowed(void)
{
	bool result = true;

	if (cutscene_is_playing())
	{
		result = false;
	}
	if (game_loop_running() && g_current_game->game_type == _game_loop_state_main_menu)
	{
		result = true;
	}
	return result;
}
