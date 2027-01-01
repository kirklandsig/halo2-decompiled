/* The game's routine that keeps its sounds going while it waits, for
   waits.c, which is host C. Built as a game file is, since the routine has
   the game's own calling convention and name.

   Skip the update in a campaign cutscene. While the picture stands still,
   feeding more words and music could put them ahead of the scene. The
   mixer still plays what the game has handed over. */

#include "base_definitions.h"
#include "globals.h"

void sound_system_update_while_waiting(void);
bool cutscene_is_playing(void);

enum { k_game_state_campaign = 1 };

extern "C" void __cdecl sound_game_update_waiting(void)
{
	if (g_current_game && g_current_game->game_mode == k_game_state_campaign && cutscene_is_playing())
		return;
	sound_system_update_while_waiting();
}
