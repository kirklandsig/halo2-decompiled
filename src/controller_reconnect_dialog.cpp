// @flags /O1 /Gr
/* Whether the dialog that asks for an unplugged controller may show now. controller_reconnect_dialog_update
   asks before it shows the dialog. */

#include "base_definitions.h"
#include "globals.h"
#include "controller_reconnect_dialog.h"
#include "cutscene_state.h"
#include "game_loop_status.h"

/* False during a cutscene, but always true while the game loop runs the main menu (state 3). */
// @retail 0x2365f7
bool controller_reconnect_dialog_allowed(void)
{
	bool result = true;

	if (cutscene_is_playing())
	{
		result = false;
	}
	if (game_loop_running() && g_current_game_options->state == 3)
	{
		result = true;
	}
	return result;
}
