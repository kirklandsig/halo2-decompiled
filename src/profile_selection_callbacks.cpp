// @flags /O1 /Gr
#include "base_definitions.h"
#include "window_channels.h"
#include "loop_allocator.h"
#include "ui_widget_base.h"

/* the characters whose glyphs are loaded ahead of time */
word const g_profile_list_uppercase_letters[28] = { 'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M', 'N', 'O', 'P', 'Q', 'R', 'S', 'T', 'U', 'V', 'W', 'X', 'Y', 'Z', 0 };
word const g_profile_list_lowercase_letters[28] = { 'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l', 'm', 'n', 'o', 'p', 'q', 'r', 's', 't', 'u', 'v', 'w', 'x', 'y', 'z', 0 };
word const *const g_gamertag_allowed_digits = L"0123456789";

bool text_string_is_ready(word const *string, long font);
long g_profile_pending_delete_index = NONE;
long g_saved_game_request_count;

void profile_list_rebuild(void *p);
void profile_list_focus_preferred(c_profile_selection_list_base *p);
void profile_list_refresh_keep_focus(void *p);

// @retail 0x18f3d4 deleting c_profile_mode_list

// @retail 0x18f40e destructor c_profile_mode_list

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
/* ---- lane O ---- */

bool g_online_auto_signin_attempted;

bool transport_is_started(void);
void __stdcall saved_game_delete_and_reindex(long index);
extern "C" unsigned long __stdcall XGetAutoLogonFlag(void);

// Deletes the unreadable profile on confirmation and clears the pending profile index.
// @retail 0x24aad1
bool __stdcall dialog_callback_delete_unreadable_profile(long)
{
	saved_game_delete_and_reindex(g_profile_pending_delete_index);
	g_profile_pending_delete_index = NONE;
	return true;
}

/* true when the console should sign in automatically */
// @retail 0x24aae8
bool online_can_sign_in_automatically()
{
	bool result = false;

	if (!g_online_auto_signin_attempted && transport_is_started() && XGetAutoLogonFlag() == 1)
		result = true;

	return result;
}