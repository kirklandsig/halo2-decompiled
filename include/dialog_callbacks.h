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

/* Request the main menu without signing out. */
bool __stdcall dialog_callback_return_to_main_menu(long controller);

/* Signs out through the window manager, requests the main menu and returns true to close the dialog.
   Yields to other ready threads first. */
bool __stdcall dialog_callback_leave_sessions(long controller);

/* Leave the party and match, end online logon and request the main menu without yielding first. */
void dialog_callback_leave_sessions_to_main_menu();

/* Sign out every player slot and request the main menu. */
bool __stdcall dialog_callback_sign_out_to_main_menu(long controller);

/* End online logon. Open sign-in for the signed-in controllers, or the initial screen if no slot is active. */
bool __stdcall dialog_callback_split_screen_sign_in(long controller);
bool __stdcall dialog_callback_system_link_sign_in(long controller);

/* Launch the selected dashboard page. */
bool __stdcall dialog_callback_dashboard_network_configuration(long controller);
bool __stdcall dialog_callback_dashboard_online_menu(long controller);
bool __stdcall dialog_callback_dashboard_memory(long controller);

/* Tell the memory page how many blocks the profile, variant or minimum save space requires. */
bool __stdcall dialog_callback_dashboard_memory_for_profile(long controller);
bool __stdcall dialog_callback_dashboard_memory_for_game_variant(long controller);
bool __stdcall dialog_callback_dashboard_memory_for_minimum_storage(long controller);

#endif
