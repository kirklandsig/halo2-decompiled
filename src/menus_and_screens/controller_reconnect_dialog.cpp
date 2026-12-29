// @flags /O1 /Gr

#include "globals.h"
#include "controller_reconnect_dialog.h"
#include "cutscene_state.h"
#include "game_loop_status.h"

// Defers the reconnect prompt during cutscenes outside the main menu.
// For the dialog and campaign pause, see controller_reconnect_dialog_update in player_slot_state.cpp.
// @retail 0x2365f7
bool controller_reconnect_dialog_allowed(void)
{
	bool result = true;

	if (cutscene_is_playing())
	{
		result = false;
	}
	if (game_loop_running() && g_current_game->game_mode == _game_mode_main_menu)
	{
		result = true;
	}
	return result;
}
