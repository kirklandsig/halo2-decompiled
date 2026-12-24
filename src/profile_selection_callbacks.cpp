// @flags /O1 /Gr
/* Keeps the list of saved profiles up to date while it is shown, offers to delete a profile that cannot be
   read, and tells whether the console may sign in online by itself. */
#include "base_definitions.h"
#include "window_channels.h"
#include "loop_allocator.h"
#include "ui_widget_base.h"

/* the characters that the list asks the font cache for at every update, so that they are loaded before a name
   or gamertag needs them */
word const g_profile_list_uppercase_letters[28] = { 'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M', 'N', 'O', 'P', 'Q', 'R', 'S', 'T', 'U', 'V', 'W', 'X', 'Y', 'Z', 0 };
word const g_profile_list_lowercase_letters[28] = { 'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l', 'm', 'n', 'o', 'p', 'q', 'r', 's', 't', 'u', 'v', 'w', 'x', 'y', 'z', 0 };
word const *const g_gamertag_allowed_digits = L"0123456789";

bool text_string_is_ready(word const *string, long font);
/* the profile file that could not be read, while the dialog asks whether to delete it */
long g_profile_pending_delete_index = NONE;
/* the requests for saved games that are still open; the list does not read files meanwhile */
long g_saved_game_request_count;

void profile_list_rebuild(void *p);
void profile_list_focus_preferred(c_profile_selection_list_base *p);
void profile_list_refresh_keep_focus(void *p);

// @retail 0x18f3d4 deleting c_profile_mode_list

// @retail 0x18f40e destructor c_profile_mode_list

/* Fills the list and focuses the profile this controller used last. */
// @retail 0x249fa3
void c_profile_selection_list_base::v1()
{
	g_profile_pending_delete_index = NONE;
	profile_list_rebuild(this);
	((c_widget *)this)->c_widget::v9();
	profile_list_focus_preferred(this);
}

// @retail 0x249fc0
void c_profile_selection_list_base::v2()
{
	g_profile_pending_delete_index = NONE;
	((c_widget *)this)->c_widget::v10();
}

/* Rebuilds the list when the edit of a profile has ended or an unreadable profile has been deleted, and
   brings the cached profiles up to date. */
// @retail 0x24a01f
void c_profile_selection_list_base::v3()
{
	text_string_is_ready(g_profile_list_lowercase_letters, 1);
	text_string_is_ready(g_gamertag_allowed_digits, 1);
	text_string_is_ready(g_profile_list_uppercase_letters, 1);

	if (g_saved_game_request_count <= 0)
	{
		if ((previous_edit_index != NONE && g_window_manager.profile_edit.profile_index == NONE) || (needs_delete_refresh && g_profile_pending_delete_index == NONE))
		{
			profile_list_refresh_keep_focus(this);
			needs_delete_refresh = false;
		}
		previous_edit_index = g_window_manager.profile_edit.profile_index;
		v24();
	}
	((c_widget *)this)->c_widget::v11();
}

/* set by online_find_automatic_signin_user, which tries the automatic sign-in only once */
bool g_online_auto_signin_attempted;

bool transport_is_started(void);
void __stdcall saved_game_delete_and_reindex(long index);
extern "C" unsigned long __stdcall XGetAutoLogonFlag(void);

// Deletes the profile that could not be read, once the player has agreed to it.
// @retail 0x24aad1
bool __stdcall dialog_callback_delete_unreadable_profile(long)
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