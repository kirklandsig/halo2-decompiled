/* The campaign pause menu and the callback that asks the main loop to quit the game. */

#ifndef PAUSE_GAME_H
#define PAUSE_GAME_H

/* The low word of the selected item identifies the menu row. */
enum e_pause_game_item
{
	_pause_game_item_resume,
	_pause_game_item_revert,
	_pause_game_item_restart_level,
	_pause_game_item_settings,
	_pause_game_item_quit,

	k_pause_game_item_count
};

/* Sets the quit flag and returns true to close the dialog, regardless of which controller confirms. */
bool __stdcall pause_game_quit_confirmed(long controller_index);

#endif
