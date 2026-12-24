/* The game's routine that keeps its sounds going while it waits, for
   waits.c, which is host C. Built as a game file is, since the routine has
   the game's own calling convention and name.

   Not in a cutscene of the campaign: its picture stands still while the
   driver works, and words and music that went on would be ahead of the lips
   and of the scene for the rest of it. There the sounds stop with the
   picture, once what the game has handed over is played. (The menus' map
   counts as a cutscene too for its first seconds, and has nothing to be
   ahead of.) */

#include "base_definitions.h"
#include "globals.h"

void sound_system_update_while_waiting(void);
bool cutscene_is_playing(void);

enum { k_game_state_campaign = 1 };

extern "C" void __cdecl sound_game_update_waiting(void)
{
	if (g_current_game_options && g_current_game_options->state == k_game_state_campaign && cutscene_is_playing())
		return;
	sound_system_update_while_waiting();
}
