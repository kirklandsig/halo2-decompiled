// @flags /O1 /Gr
/* What happens when a player agrees to a dialog that leaves the game: it goes to a page of the console's
   dashboard, to the main menu, or to the sign in screen of up to four players. */

#include "base_definitions.h"
#include <xtl.h>
#include "screen_widgets.h"
#include "ui_widget_base.h"
#include "saved_game_storage.h"
#include "dialog_callbacks.h"
#include "saved_game_storage_blocks.h"
#include "window_manager.h"
#include "record_pool.h"
#include "signin_screen.h"

/* opens the dashboard at a page; never returns (xbox_image_launch.cpp) */
void xbox_open_system_menu(long page, dword context, dword parameter1, dword parameter2);
/* Requests the main menu map or opens its initial screen if the menu is already running. */
void __stdcall main_menu_request(long reason);
/* Leaves both network sessions and ends the online logon. */
void window_manager_sign_out();
/* signs every controller out (player_slot_state.cpp) */
void player_slots_sign_out_all(void);

/* the letter of the drive that the memory page is asked to make room on, that of the user data */
#define k_dashboard_memory_drive 'u'

/* passed to main_menu_request and window_manager_open_initial_screen to open the default initial screen */
enum
{
	_main_menu_reason_default = 0
};

/* goes back to the main menu; session_lobby_on_state_change shows the dialog */
// @retail 0x23690b
bool __stdcall dialog_callback_return_to_main_menu(long controller)
{
	main_menu_request(_main_menu_reason_default);
	return true;
}

// @retail 0x236917
bool __stdcall dialog_callback_dashboard_network_configuration(long controller)
{
	xbox_open_system_menu(_dashboard_page_network_configuration, 0, 0, 0);
	return true;
}

/* Yields to other ready threads before leaving the sessions for the main menu. */
// @retail 0x236926
bool __stdcall dialog_callback_leave_sessions(long controller)
{
	Sleep(0);
	dialog_callback_leave_sessions_to_main_menu();
	return true;
}

// @retail 0x236937
bool __stdcall dialog_callback_dashboard_online_menu(long controller)
{
	xbox_open_system_menu(_dashboard_page_online_menu, 0, 0, 0);
	return true;
}

/* Ends the online logon as well as leaving both sessions before requesting the main menu. */
// @retail 0x236946
void dialog_callback_leave_sessions_to_main_menu()
{
	window_manager_sign_out();
	main_menu_request(_main_menu_reason_default);
}

// @retail 0x236953
bool __stdcall dialog_callback_sign_out_to_main_menu(long controller)
{
	player_slots_sign_out_all();
	main_menu_request(_main_menu_reason_default);
	return true;
}

// @retail 0x236964
bool __stdcall dialog_callback_dashboard_memory(long controller)
{
	xbox_open_system_menu(_dashboard_page_memory, 0, 0, 0);
	return true;
}

/* opens the dashboard's memory page and asks for the blocks that a profile takes */
// @retail 0x236973
bool __stdcall dialog_callback_dashboard_memory_for_profile(long controller)
{
	xbox_open_system_menu(_dashboard_page_memory, 0, k_dashboard_memory_drive, saved_game_file_type_size_in_blocks(_saved_game_type_profile));
	return true;
}

/* opens the dashboard's memory page and asks for the blocks that a game variant takes */
// @retail 0x236989
bool __stdcall dialog_callback_dashboard_memory_for_game_variant(long controller)
{
	xbox_open_system_menu(_dashboard_page_memory, 0, k_dashboard_memory_drive, saved_game_file_type_size_in_blocks(k_saved_game_file_first_variant_type));
	return true;
}

/* opens the dashboard's memory page and asks for the blocks that the game needs at least */
// @retail 0x23699f
bool __stdcall dialog_callback_dashboard_memory_for_minimum_storage(long controller)
{
	xbox_open_system_menu(_dashboard_page_memory, 0, k_dashboard_memory_drive, minimal_storage_size_in_blocks());
	return true;
}

/* ends the online tasks and each controller's online state (online_logon.cpp) */
void online_logon_end(void);
short player_slot_count_active(void);
/* the controllers that are signed in, one bit each (player_slot_state.cpp) */
word player_slots_signed_in_mask(void);
/* the sign in screen of up to four players, for split screen and for system link (signin_screen.cpp) */
c_ui_screen *__stdcall signin_screen_load_split_screen(s_screen_parameters *parameters);

/* Goes on to split screen: ends the online state and opens the sign in screen, or the first screen of the
   game if no player is active. */
// @retail 0x236877
bool __stdcall dialog_callback_split_screen_sign_in(long controller)
{
	online_logon_end();
	if (player_slot_count_active() > 0)
	{
		s_screen_parameters parameters;

		parameters.field_c = 0;
		screen_parameters_initialize((s_screen_parameters *)&parameters, 0, 0, player_slots_signed_in_mask(), _window_channel_menu, k_window_channel_shared_window, (long)signin_screen_load_split_screen);
		parameters.load(&parameters);
	}
	else
	{
		window_manager_open_initial_screen(_main_menu_reason_default);
	}
	return true;
}

/* Goes on to system link: ends the online state and opens the sign in screen, or the first screen of the game
   if no player is active. */
// @retail 0x2368c1
bool __stdcall dialog_callback_system_link_sign_in(long controller)
{
	online_logon_end();
	if (player_slot_count_active() > 0)
	{
		s_screen_parameters parameters;

		parameters.field_c = 0;
		screen_parameters_initialize((s_screen_parameters *)&parameters, 0, 0, player_slots_signed_in_mask(), _window_channel_menu, k_window_channel_shared_window, (long)signin_screen_load_system_link);
		parameters.load(&parameters);
	}
	else
	{
		window_manager_open_initial_screen(_main_menu_reason_default);
	}
	return true;
}
