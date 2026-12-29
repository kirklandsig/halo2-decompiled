/* The list of saved profiles and the two screens that show it. On c_profile_mode_screen a controller signs in
   with a profile. On c_profile_select_screen a controller picks a profile to edit, and the screen shows the
   focused profile's settings, appearance and campaign progress beside the list. */

#ifndef PROFILE_SELECT_SCREEN_H
#define PROFILE_SELECT_SCREEN_H

#include "screen_widgets.h"
#include <string.h>

/* The lists cache only the rows on screen. */
enum
{
	k_profile_display_name_length = 50,
	k_profile_mode_row_count = 4,
	k_profile_select_row_count = 6
};

/* The base of the sign-in and editing lists. Both focus the profile remembered for the controller
   if present, refresh visible entries after edits or deletions and handle the row that creates a profile. */
class c_profile_selection_list_base : public c_list_widget_with_items
{
public:
	c_profile_selection_list_base(word user_flags);
	/* Rebuilds the list and calls profile_list_focus_preferred for this controller. */
	virtual void initialize();
	/* Drops the pending deletion when the list closes. */
	virtual void dispose();
	/* Refreshes the cache for the visible rows. Rebuilds the list first when an edit ends or
	   a pending deletion clears. Both steps wait until no saved game request is outstanding. */
	virtual void update_tree();
	/* Returns the row widgets. get_item_count gives their capacity, including unused rows. */
	virtual void *get_item_data() = 0;
	virtual long get_item_count() = 0;
	/* Returns the cache of s_profile_list_entry records and writes its capacity to count. */
	virtual void *get_companion_entries(long *count) = 0;
	/* Fills the row widget with a profile's name and appearance or the option to create a profile. */
	virtual void bind_item_row(c_ui_widget *item, long unused);
	/* Looks up a file index and returns its cached colors, model and emblem, or null. */
	virtual void *profile_list_get_appearance(long file_index);
	/* Loads the profiles of the visible rows into the cache. Reuses entries for rows still visible. Shows
	   pending edits in place of the saved settings. If a file cannot be read, uses its title with empty
	   settings. */
	virtual void refresh_cached_records();
	/* Gets the name to show for a cached profile, or an empty string for an uncached file. append_gamertag
	   adds the gamertag if present. */
	virtual word const *profile_list_get_display_name(long file_index, bool append_gamertag);
	/* Opens the keyboard with the first free name and returns true, or shows a storage error
	   and returns false. In the sign-in list, a new profile starts sign-in if nobody is signed
	   in yet. The player may need to choose an online account. Otherwise, if someone is
	   already signed in, the new profile opens for editing. */
	bool profile_list_prompt_new_name(long controller);
	/* Opens the keyboard to name a new profile, opens the selected profile's actions in edit mode
	   or starts sign-in with the selected profile. Offers to delete an unreadable file.
	   datum_index identifies the row in the list pool. The row holds the profile's file index. */
	void profile_list_on_selection(s_widget_event_header **controller, long *datum_index);

	byte requires_online_sign_in;
	bool is_edit_mode;
	bool is_delete_pending;
	byte unknown8b;
	/* File index of the profile being edited at the last cache refresh, or NONE.
	   The list rebuilds when the edit ends. */
	long previous_edit_index;
	c_list_item_handler selection_callback;
};

/* Each visible row can keep one saved profile. NONE marks a free entry. The display name has
   room for the gamertag in parentheses. */
struct s_profile_list_entry
{
	s_profile_list_entry();
	long profile_index;
	s_player_profile_settings settings;
	word display_name[k_profile_display_name_length];
};

/* The list of the sign-in screen (profile_mode_screen.h). */
class c_profile_mode_list : public c_profile_selection_list_base
{
public:
	c_profile_mode_list(word user_flags);
	virtual void *get_item_data();
	virtual long get_item_count() { return k_profile_mode_row_count; }
	virtual void *get_companion_entries(long *count);

	c_ui_list_entry entries[k_profile_mode_row_count];
	s_profile_list_entry profiles[k_profile_mode_row_count];
};

/* The six visible rows of the profile editor and their cached settings. */
class c_profile_select_list : public c_profile_selection_list_base
{
public:
	c_profile_select_list(word user_flags);
	virtual void *get_item_data() { return entries; }
	virtual long get_item_count();
	virtual void *get_companion_entries(long *count);

	c_ui_list_entry entries[k_profile_select_row_count];
	s_profile_list_entry items[k_profile_select_row_count];
};

/* The same fields as s_profile_list_entry. profile_select_screen.cpp reads the records from get_companion_entries
   through this type, and the editing screen keeps its copy of the focused profile in it.
   The screen builds that copy inline to match the original's code. */
struct s_profile_list_cached_entry
{
	__forceinline s_profile_list_cached_entry()
	{
		profile_index = NONE;
		memset(&settings, 0, sizeof(settings));
	}
	long profile_index;
	s_player_profile_settings settings;
	word display_name[k_profile_display_name_length];
};

/* The editor previews the focused profile's controls, campaign progress and appearance.
   The new profile row uses default text and hides both models. */
class c_profile_select_screen : public c_screen_with_menu
{
public:
	c_profile_select_screen(long channel, long window_slot, word user_flags);
	/* Refreshes the model, settings and campaign progress beside the focused row. */
	virtual void update_tree();
	/* Restores screen focus, then selects the preferred profile if present. */
	virtual void restore_focus(s_screen_focus *focus);
	virtual screen_load_proc get_load_proc();
	/* Returns the focused profile's cache entry and saves a copy. Without a cached profile in
	   focus, returns the saved copy, initially all zeros. */
	s_profile_list_cached_entry *profile_select_get_current_entry();
	/* Tells whether the row for creating a profile has focus. Keeps the previous answer while no row
	   has focus. */
	bool profile_select_is_new_entry();

	c_profile_select_list profile_choices;
	s_profile_list_cached_entry selected;
	bool is_new_entry_focused;
};

/* The sign-in screen remembers which loader to use when the player returns to it. */
class c_profile_mode_screen : public c_screen_with_menu
{
public:
	c_profile_mode_screen(long channel, long window_slot, word user_flags);
	/* Passes the sign-in mode to the list before it loads. */
	virtual void before_load();
	/* Shows the second heading while the machine is in a party. Shows the first when the
	   machine starts leaving or has no party. */
	virtual void on_loaded();
	virtual screen_load_proc get_load_proc();

	c_profile_mode_list menu;
	/* When set, choosing a saved profile tries automatic sign-in or opens the account picker.
	   If the network is down, the screen closes without signing in. */
	bool sign_in_online;
};

/* Rebuilds the rows and clears the profile cache. Sign-in skips profiles already in use except for
   built-in profiles. The editor leaves out built-in profiles.
   The first row offers to create a profile unless the machine is in a party it has not begun to leave. */
void __fastcall profile_list_rebuild(void *profile_selection);

/* Looks up the controller's remembered profile name on the hard disk and among built-in profiles,
   skipping memory units. Focuses the first matching file if its index is in the list. */
void __fastcall profile_list_focus_preferred(c_profile_selection_list_base *profile_selection);

#endif
