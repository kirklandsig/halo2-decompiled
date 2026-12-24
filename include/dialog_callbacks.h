/* The callbacks of the choice dialogs that leave the game: for a page of the console's dashboard, for the
   main menu, or for the sign in screen of up to four players (src/dialog_callbacks.cpp). Each takes the
   controller that chose and returns true, which closes the dialog. */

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

bool __stdcall dialog_callback_return_to_main_menu(long controller);
bool __stdcall dialog_callback_dashboard_network_configuration(long controller);
bool __stdcall dialog_callback_leave_sessions(long controller);
bool __stdcall dialog_callback_dashboard_online_menu(long controller);
void dialog_callback_leave_sessions_to_main_menu();
bool __stdcall dialog_callback_sign_out_to_main_menu(long controller);
bool __stdcall dialog_callback_dashboard_memory(long controller);
bool __stdcall dialog_callback_dashboard_memory_for_profile(long controller);
bool __stdcall dialog_callback_dashboard_memory_for_game_variant(long controller);
bool __stdcall dialog_callback_dashboard_memory_for_minimum_storage(long controller);
bool __stdcall dialog_callback_split_screen_sign_in(long controller);
bool __stdcall dialog_callback_system_link_sign_in(long controller);

#endif
