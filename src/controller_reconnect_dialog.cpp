// @flags /O1 /Gr
/* Whether the dialog that asks for an unplugged controller may show now. controller_reconnect_dialog_update
   asks before it shows the dialog. */

#include "base_definitions.h"
#include "globals.h"
#include "game_loop.h"
#include "controller_reconnect_dialog.h"
#include "cutscene_state.h"
#include "game_loop_status.h"

/* False during a cutscene, but always true in the main menu. */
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
