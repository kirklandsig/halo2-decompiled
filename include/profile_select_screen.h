/* The list of saved profiles, from which a controller signs in or picks a profile to edit, and the screen
   that shows the focused profile's settings and appearance beside that list. */

#ifndef PROFILE_SELECT_SCREEN_H
#define PROFILE_SELECT_SCREEN_H

#include "screen_widgets.h"
#include <string.h>

/* Both profile lists use the same callbacks to focus the last profile, refresh visible
   entries after edits or deletions and handle the row that creates a profile. */
class c_profile_selection_list_base : public c_list_widget_with_items
{
public:
	c_profile_selection_list_base(word user_flags);
	/* Both lists inherit slots 1 through 3 from this base. */
	virtual void initialize();
	virtual void dispose();
	virtual void update_tree();
	virtual void *get_item_data() = 0;
	virtual long get_item_count() = 0;
	virtual void *get_items(long *count) = 0;
	/* Each row shows a profile's name and appearance or the option to create a profile. */
	virtual void bind_item_row(c_ui_widget *item, long);
	virtual void *profile_list_get_appearance(long index);
	/* Only visible profiles need a place in the cache. */
	virtual void refresh_cached_records();
	virtual word const *profile_list_get_display_name(long index, bool append);
	bool profile_list_prompt_new_name(long controller);
	void profile_list_on_selection(s_controller_reference **controller, long *item);
	byte requires_online_sign_in;
	bool is_edit_mode;
	bool is_delete_pending;
	byte unknown8b;
	long previous_edit_index;
	c_list_item_handler selection_callback;
};

/* A saved profile as a list keeps it while an item shows it: the profile's file index, a copy of its settings and the
   name as it is displayed. */
enum { k_profile_display_name_length = 50 };
struct s_profile_list_entry
{
	s_profile_list_entry();
	long profile_index;
	s_player_profile_settings settings;
	word display_name[k_profile_display_name_length];
};

/* The profiles that the two lists show at a time. */
enum
{
	k_profile_mode_row_count = 4,
	k_profile_select_row_count = 6
};

/* The list of the sign-in screen (profile_mode_screen.h). */
class c_profile_mode_list : public c_profile_selection_list_base
{
public:
	c_profile_mode_list(word user_flags);
	virtual void *get_item_data();
	virtual long get_item_count() { return k_profile_mode_row_count; }
	virtual void *get_items(long *count);

	c_ui_list_entry entries[k_profile_mode_row_count];
	s_profile_list_entry profiles[k_profile_mode_row_count];
};

struct s_profile_list_cached_entry;

/* The list of the profile selection screen. The original has one function for its count and for those of the lists
   with as many rows: friends, player actions, profile editing, variants and controller settings. */
class c_profile_select_list : public c_profile_selection_list_base
{
public:
	c_profile_select_list(word user_flags);
	/* Both profile lists use the same code to return their row widgets. */
	virtual void *get_item_data() { return entries; }
	virtual long get_item_count();
	virtual void *get_items(long *count);

	c_ui_list_entry entries[k_profile_select_row_count];
	s_profile_list_entry items[k_profile_select_row_count];
};

/* The screen builds its copy of s_profile_list_entry inline to match the original's code. */
struct s_profile_list_entry_inline
{
	__forceinline s_profile_list_entry_inline()
	{
		profile_index = NONE;
		memset(&settings, 0, sizeof(settings));
	}
	long profile_index;
	s_player_profile_settings settings;
	word display_name[k_profile_display_name_length];
};

/* The screen keeps the last focused profile for times when no saved profile has focus.
   The list starts at offset 0x614, the 0x248-byte copy at 0x176c and the focus flag at 0x19b4. */
class c_profile_select_screen : public c_screen_with_menu
{
public:
	c_profile_select_screen(long channel, long window_slot, word user_flags);
	virtual void update_tree();
	virtual void restore_focus(s_screen_focus *focus);
	virtual screen_load_proc get_load_proc();
	s_profile_list_cached_entry *profile_select_get_current_entry();
	bool profile_select_is_new_entry();
	c_profile_select_list profile_choices;
	s_profile_list_entry_inline selected;
	bool is_new_entry_focused;
};

class c_profile_mode_screen : public c_screen_with_menu
{
public:
	c_profile_mode_screen(long channel, long window_slot, word user_flags);
	virtual void before_load();
	virtual void on_loaded();
	virtual screen_load_proc get_load_proc();
	c_profile_mode_list menu;
	/* When set, choosing a profile also signs it in online. */
	bool sign_in_online;
};

/* Rebuilds the rows and clears the profile cache. Sign-in includes built-in profiles and skips those in
   use. The first row offers to create a profile unless the machine is in a party it has not begun to
   leave. */
void __fastcall profile_list_rebuild(void *profile_list);

/* Focuses the profile that this controller used last, if the list has it. */
void __fastcall profile_list_focus_preferred(c_profile_selection_list_base *profile_list);

#endif
