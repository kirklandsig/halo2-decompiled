/* The list of the campaign's pause screen: resume, revert to the last checkpoint, restart the level, open
   the controller settings, and quit. */

#ifndef PAUSE_GAME_H
#define PAUSE_GAME_H

/* The rows of the menu. */
enum e_pause_game_item
{
	_pause_game_item_resume,
	_pause_game_item_revert,
	_pause_game_item_restart_level,
	_pause_game_item_settings,
	_pause_game_item_quit,

	k_pause_game_item_count
};

/* Called when the player confirms the dialog. The main loop acts on the flag it sets. */
bool __stdcall pause_game_quit_confirmed(long controller_index);

#endif
