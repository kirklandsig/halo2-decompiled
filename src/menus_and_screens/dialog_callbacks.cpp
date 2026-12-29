// @flags /O1 /Gr
// What happens when a player answers a dialog: the callbacks here go to the main menu, to local sign-in or to a page of
// the dashboard (the console's own menu), or start an update of the game. A callback returns true to close the dialog.
// xbox_open_system_menu starts the dashboard in place of the game, so that call never returns.

#include "base_definitions.h"
#include <xtl.h>
#include "dialog_callbacks.h"
#include "main_map_resources.h"
#include "online_logon.h"
#include "player_slot_state.h"
#include "player_slots.h"
#include "saved_game_variant_types.h"
#include "saved_game_storage_blocks.h"
#include "screen_parameters.h"
#include "screen_widgets.h"
#include "signin_screen.h"
#include "window_manager.h"
#include "xbox_image_launch.h"

// The drive with the user's data, on which the memory page of the dashboard is asked to free blocks.
#define k_dashboard_memory_drive 'u'

// Requests the main menu without signing anyone out itself.
// @retail 0x23690b
bool __stdcall dialog_callback_return_to_main_menu(long controller)
{
	main_menu_request(_menu_open_reason_none);
	return true;
}

// Opens the network settings of the dashboard.
// @retail 0x236917
bool __stdcall dialog_callback_dashboard_network_configuration(long controller)
{
	xbox_open_system_menu(_dashboard_page_network_configuration, 0, 0, 0);
	return true;
}

/* Starts the update of the game that the online service demands. The console then restarts into its updater, so what
   follows only happens if that fails: it leaves both sessions, requests the main menu and returns true to close the
   dialog. */
// @retail 0x236926
bool __stdcall dialog_callback_update_title(long controller)
{
	XOnlineTitleUpdate(0);
	leave_sessions_and_request_main_menu();
	return true;
}

// Opens the online page of the dashboard.
// @retail 0x236937
bool __stdcall dialog_callback_dashboard_online_menu(long controller)
{
	xbox_open_system_menu(_dashboard_page_online_menu, 0, 0, 0);
	return true;
}

/* Leaves the party and the match, the two network sessions, then ends the online logon and requests the
   main menu. */
// @retail 0x236946
void leave_sessions_and_request_main_menu()
{
	window_manager_sign_out();
	main_menu_request(_menu_open_reason_none);
}

// Signs every player out and requests the main menu.
// @retail 0x236953
bool __stdcall dialog_callback_sign_out_to_main_menu(long controller)
{
	player_slots_sign_out_all();
	main_menu_request(_menu_open_reason_none);
	return true;
}

// Opens the memory page of the dashboard without asking for free blocks. Used when there are too many saved files.
// @retail 0x236964
bool __stdcall dialog_callback_dashboard_memory(long controller)
{
	xbox_open_system_menu(_dashboard_page_memory, 0, 0, 0);
	return true;
}

// Opens the memory page to free the blocks that a profile needs.
// @retail 0x236973
bool __stdcall dialog_callback_dashboard_memory_for_profile(long controller)
{
	xbox_open_system_menu(_dashboard_page_memory, 0, k_dashboard_memory_drive,
		saved_game_file_type_size_in_blocks(_saved_game_type_profile));
	return true;
}

// Opens the memory page to free the blocks that a game variant needs.
// @retail 0x236989
bool __stdcall dialog_callback_dashboard_memory_for_game_variant(long controller)
{
	xbox_open_system_menu(_dashboard_page_memory, 0, k_dashboard_memory_drive,
		saved_game_file_type_size_in_blocks(k_saved_game_file_first_variant_type));
	return true;
}

// Opens the memory page to free enough blocks for a profile, a game variant and a saved film, plus one extra block.
// @retail 0x23699f
bool __stdcall dialog_callback_dashboard_memory_for_minimum_storage(long controller)
{
	xbox_open_system_menu(_dashboard_page_memory, 0, k_dashboard_memory_drive, minimal_storage_size_in_blocks());
	return true;
}

// Continues to split-screen play without the online service. Ends the online logon and queues split-screen sign-in,
// or opens the initial screen if nobody is signed in. Returns true to close the dialog.
// @retail 0x236877
bool __stdcall dialog_callback_split_screen_sign_in(long controller)
{
	online_logon_end();
	if (player_slot_count_active() > 0)
	{
		s_screen_parameters parameters;

		parameters.unused0c = 0;
		screen_parameters_initialize(&parameters, 0, 0, player_slots_signed_in_mask(),
			_window_channel_menu, k_window_channel_shared_window, (long)signin_screen_load_split_screen);
		parameters.load(&parameters);
	}
	else
	{
		window_manager_open_initial_screen(_menu_open_reason_none);
	}
	return true;
}

// Continues to system link play without the online service. Ends the online logon and queues system link sign-in,
// or opens the initial screen if nobody is signed in. Returns true to close the dialog.
// @retail 0x2368c1
bool __stdcall dialog_callback_system_link_sign_in(long controller)
{
	online_logon_end();
	if (player_slot_count_active() > 0)
	{
		s_screen_parameters parameters;

		parameters.unused0c = 0;
		screen_parameters_initialize(&parameters, 0, 0, player_slots_signed_in_mask(),
			_window_channel_menu, k_window_channel_shared_window, (long)signin_screen_load_system_link);
		parameters.load(&parameters);
	}
	else
	{
		window_manager_open_initial_screen(_menu_open_reason_none);
	}
	return true;
}
