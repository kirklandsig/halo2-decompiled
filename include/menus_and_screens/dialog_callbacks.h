/* Dialog choices can leave a game, sign players out, reopen sign-in or launch the dashboard.
   The choice callbacks ignore the controller index and return true to close the dialog.
   Launching the dashboard never returns. */

#ifndef DIALOG_CALLBACKS_H
#define DIALOG_CALLBACKS_H

#include "base_definitions.h"

/* the pages of the dashboard that xbox_open_system_menu (xbox_image_launch.cpp) can open */
enum e_dashboard_page
{
	_dashboard_page_main_menu = 0,
	_dashboard_page_memory,
	_dashboard_page_network_configuration,
	_dashboard_page_new_account_signup,
	_dashboard_page_account_management,
	_dashboard_page_online_menu
};

/* Requests the main menu without signing out and returns true to close the dialog. */
bool __stdcall dialog_callback_return_to_main_menu(long controller);

/* Starts the update of the game, for which the console restarts. If that fails, signs out through the window manager,
   requests the main menu and returns true to close the dialog. */
bool __stdcall dialog_callback_update_title(long controller);

/* Leave the party and match, end online logon and request the main menu. */
void leave_sessions_and_request_main_menu();

/* Signs out every player slot, requests the main menu and returns true to close the dialog. */
bool __stdcall dialog_callback_sign_out_to_main_menu(long controller);

/* Ends online logon, opens the next screen and returns true to close the dialog.
   Opens split-screen or system link sign-in for the signed-in controllers.
   If no slot is active, opens the initial screen instead. */
bool __stdcall dialog_callback_split_screen_sign_in(long controller);
bool __stdcall dialog_callback_system_link_sign_in(long controller);

/* Launch the selected dashboard page. */
bool __stdcall dialog_callback_dashboard_network_configuration(long controller);
bool __stdcall dialog_callback_dashboard_online_menu(long controller);
bool __stdcall dialog_callback_dashboard_memory(long controller);

/* Open the dashboard's memory page to free space for a profile, a game variant or the minimum save space.
   The minimum covers a profile, a game variant and a saved film, plus one block. */
bool __stdcall dialog_callback_dashboard_memory_for_profile(long controller);
bool __stdcall dialog_callback_dashboard_memory_for_game_variant(long controller);
bool __stdcall dialog_callback_dashboard_memory_for_minimum_storage(long controller);

#endif
