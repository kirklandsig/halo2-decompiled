// @flags /O1 /Gr
/* Keeps the visible profile list up to date, handles confirmed deletion of an unreadable profile
   and checks whether the console may sign in online automatically.
   The player's choice of a row goes to profile_list_on_selection in profile_select_screen.cpp.
   c_widget is a second view of a menu list (ui_widget_base.h). Its virtual methods must be called by their
   qualified names, as below. */
#include "base_definitions.h"
#include "window_channels.h"
#include "ui_widget_base.h"
#include "profile_selection_callbacks.h"
#include "text_layout.h"
#include "profile_select_screen.h"
#include "profile_list_refresh.h"
#include "transport_state.h"
#include "window_manager.h"

enum
{
	k_profile_alphabet_capacity = 28,
	k_profile_list_font = 1
};

/* Each update asks the font cache for these characters before a name or gamertag needs them. */
word const g_profile_list_uppercase_letters[k_profile_alphabet_capacity] =
{
	'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M',
	'N', 'O', 'P', 'Q', 'R', 'S', 'T', 'U', 'V', 'W', 'X', 'Y', 'Z', 0
};
word const g_profile_list_lowercase_letters[k_profile_alphabet_capacity] =
{
	'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l', 'm',
	'n', 'o', 'p', 'q', 'r', 's', 't', 'u', 'v', 'w', 'x', 'y', 'z', 0
};
word const *const g_profile_list_digits = L"0123456789";

/* This index identifies the unreadable profile while the player decides whether to delete it. */
long g_profile_pending_delete_index = NONE;
/* The list waits for outstanding saved game requests before refreshing its cache. */
long g_saved_game_request_count;

// @retail 0x18f3d4 deleting c_profile_mode_list

// @retail 0x18f40e destructor c_profile_mode_list

/* Fills the list and focuses the profile remembered by name for this controller, if found. */
// @retail 0x249fa3
void c_profile_selection_list_base::initialize()
{
	g_profile_pending_delete_index = NONE;
	profile_list_rebuild(this);
	((c_widget *)this)->c_widget::initialize();
	profile_list_focus_preferred(this);
}

// @retail 0x249fc0
void c_profile_selection_list_base::dispose()
{
	g_profile_pending_delete_index = NONE;
	((c_widget *)this)->c_widget::dispose();
}

/* Refreshes the cached profiles for the visible rows. When an edit ends or the pending deletion
   clears, rebuilds the list and keeps the same row number if it still exists.
   Outstanding saved game requests postpone both operations. The widget still updates. */
// @retail 0x24a01f
void c_profile_selection_list_base::update_tree()
{
	text_string_is_ready(g_profile_list_lowercase_letters, k_profile_list_font);
	text_string_is_ready(g_profile_list_digits, k_profile_list_font);
	text_string_is_ready(g_profile_list_uppercase_letters, k_profile_list_font);

	if (g_saved_game_request_count <= 0)
	{
		if ((previous_edit_index != NONE && g_window_manager.profile_edit.profile_index == NONE) ||
			(is_delete_pending && g_profile_pending_delete_index == NONE))
		{
			profile_list_refresh_keep_focus(this);
			is_delete_pending = false;
		}
		previous_edit_index = g_window_manager.profile_edit.profile_index;
		refresh_cached_records();
	}
	((c_widget *)this)->c_widget::update_tree();
}

/* online_find_automatic_signin_user sets this flag to prevent a second attempt. */
bool g_online_auto_signin_attempted;

extern "C" unsigned long __stdcall XGetAutoLogonFlag(void);

// Tries to delete the unreadable profile after confirmation and always returns true to close the dialog.
// Updates the profile file indices of signed-in players and clears the pending index even if deletion fails.
// @retail 0x24aad1
bool __stdcall dialog_callback_delete_unreadable_profile(long unused)
{
	saved_game_delete_and_reindex(g_profile_pending_delete_index);
	g_profile_pending_delete_index = NONE;
	return true;
}

/* Tells whether an automatic sign-in may still be tried: the network is up, the console's setting allows it
   and no attempt has been made. */
// @retail 0x24aae8
bool online_can_sign_in_automatically()
{
	bool result = false;

	if (!g_online_auto_signin_attempted && transport_is_started() && XGetAutoLogonFlag() == 1)
		result = true;

	return result;
}
