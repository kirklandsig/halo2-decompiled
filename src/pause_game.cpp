// @flags /O1 /Gr
/* The list of the campaign's pause screen: resume, revert to the last checkpoint, restart the level, open the
   controller settings, and quit. A dialog asks before the level is restarted or the game is quit. */

#include "main_globals.h"
#include "screen_parameters.h"
#include "dialog_screens.h"
#include "screen_widgets.h"
#include "user_interface_lists.h"
#include "pause_game.h"
#include "menu_screens.h"
#include "player_slots.h"

// Asks the main loop to quit the game and returns true to close the dialog when a player confirms.
// @retail 0x2323ab
bool __stdcall pause_game_quit_confirmed(long controller_index)
{
	main_globals.quit_game = true;
	return true;
}

// Asks the main loop to restart the level and returns true to close the dialog when a player confirms.
// @retail 0x2323b7
bool __stdcall pause_game_restart_level_confirmed(long controller_index)
{
	main_globals.reset_map = true;
	return true;
}

// Asks the main loop to restore the last checkpoint and starts closing the pause screen without asking for
// confirmation.
// @retail 0x23216c
void pause_game_list_choose_revert(c_ui_widget *screen)
{
	main_globals.revert_pending = true;
	screen->start_animation(_widget_animation_close);
}

// Queues the dialog that asks whether to restart the level and starts closing the pause screen.
// @retail 0x23217b
void pause_game_list_choose_restart_level(c_ui_widget *screen, s_controller_reference **controller)
{
	dialog_choice_show(_window_channel_submenu, _dialog_restart_level, k_window_channel_shared_window,
		1 << (*controller)->controller_index, pause_game_restart_level_confirmed, 0, 0);
	screen->start_animation(_widget_animation_close);
}

// Starts closing the pause screen and queues controller settings in the same window for the player who chose Settings.
// @retail 0x2321ab
void pause_game_list_choose_settings(c_ui_screen *screen, s_controller_reference **controller)
{
	s_screen_parameters parameters;
	long window;
	long channel;

	screen->start_animation(_widget_animation_close);
	parameters.unused0c = 0;
	window = screen->get_window_slot();
	channel = screen->get_channel();
	screen_parameters_initialize(&parameters, 0, 0, 1 << (*controller)->controller_index,
		channel, window, (long)mp_controller_settings_screen_load);
	parameters.load(&parameters);
}

// Queues the dialog that asks whether to quit the game and starts closing the pause screen. The dialog has
// another text if several players are active on this console.
// @retail 0x2321fc
void pause_game_list_choose_quit(c_ui_widget *screen, s_controller_reference **controller)
{
	long dialog_id = _dialog_quit_campaign;

	if (player_slot_count_active() > 1)
	{
		dialog_id += _dialog_quit_campaign_of_several - _dialog_quit_campaign;
	}
	dialog_choice_show_default(_window_channel_submenu, k_window_channel_shared_window,
		1 << (*controller)->controller_index, pause_game_quit_confirmed, dialog_id);
	screen->start_animation(_widget_animation_close);
}

// Carries out the item that the player chose on the pause screen. The low 16 bits identify the item, an
// e_pause_game_item. Resume only closes the screen. Any unrecognized item opens the quit dialog.
// @retail 0x231fe3
void c_pause_game_list::handle_item(s_controller_reference **controller, long *item)
{
	c_ui_screen *screen = get_screen();

	switch (*item & k_record_pool_index_mask)
	{
	case _pause_game_item_resume:
		screen->start_animation(_widget_animation_close);
		break;
	case _pause_game_item_revert:
		pause_game_list_choose_revert(screen);
		break;
	case _pause_game_item_restart_level:
		pause_game_list_choose_restart_level(screen, controller);
		break;
	case _pause_game_item_settings:
		pause_game_list_choose_settings(screen, controller);
		break;
	default:
		pause_game_list_choose_quit(screen, controller);
		break;
	}
}
