// @flags /O1 /Oi /Gr
/* The list of saved profiles, from which a controller signs in or picks a profile to edit, and the screen
   that shows the focused profile's settings, appearance and campaign progress beside that list.
   That screen, c_profile_select_screen, is for editing. The sign-in screen, c_profile_mode_screen, is in
   profile_mode_screen.cpp. Only its on_loaded, which chooses the heading, is here.
   Start at profile_list_on_selection for the choice and c_profile_select_screen::update_tree for the display. */

#include "saved_game_variant_types.h"
#include "string_handles.h"
#include "base_definitions.h"
#include "window_channels.h"
#include "screen_widgets.h"
#include "data_array.h"
#include "player_slot_sign_in.h"
#include "dialog_screens.h"
#include "ui_widget_base.h"
#include "settings_and_options_screens.h"
#include <wchar.h>
#include <string.h>

#include "profile_select_screen.h"
#include "player_slots.h"
#include "window_manager.h"
#include "record_pool.h"
#include "party_and_match_sessions.h"
#include "widget_buttons_and_text.h"
#include "unicode_characters.h"
#include "unicode_strings.h"
#include "profile_selection_callbacks.h"
#include "ui_widgets.h"
#include "array_fill.h"
#include "saved_game_catalog.h"
#include "saved_game_storage.h"
#include "list_widget_navigation.h"
#include "transport_state.h"
#include "saved_preferences.h"
#include "online_account_picker.h"
#include "level_catalog.h"
#include "localized_definition_text.h"
#include "settings_menu_rows.h"
#include "user_interface_lists.h"
#include "game_loop.h"
#include "gamepad_preferences.h"
#include "screen_text_entry.h"
#include "player_model_names.h"

CHECK_SIZE(s_profile_list_cached_entry, 0x248);

enum
{
	_text_new_profile = 0x12000195,

	/* How many file indices refresh_cached_records sets aside. The two lists show four and six rows. */
	k_profile_row_limit = 16,

	/* The heading of c_profile_mode_screen and the two strings it can show */
	_profile_mode_heading_label = 1,
	_profile_mode_heading_strings = 0,  /* the block of strings in the screen's tag */
	_profile_mode_heading_no_party = 0,
	_profile_mode_heading_in_party = 1,

	/* The labels and the image of c_profile_select_screen that update_tree fills */
	_profile_hidden_label = 3,
	_profile_stick_layout_label = 4,
	_profile_button_layout_label = 5,
	_profile_map_label = 6,
	_profile_difficulty_label = 7,
	_profile_new_image = 6
};

// Opens the keyboard to name a new profile and returns true. If no name is free, it requests a dialog and
// returns false. An unmounted hard disk returns false without a dialog.
// In edit mode, the controller gets the new profile and its settings open.
// In sign-in mode, the new profile starts sign-in if nobody is signed in yet.
// The player may need to choose an online account. If somebody is signed in,
// only the new profile's settings open.
// @retail 0x24a2e7
bool c_profile_selection_list_base::profile_list_prompt_new_name(long controller)
{
	long keyboard_type = _virtual_keyboard_new_profile;
	if (!is_edit_mode)
		keyboard_type = player_slot_count_active() ? _virtual_keyboard_new_profile_to_edit :
			_virtual_keyboard_new_profile_to_sign_in;
	return profile_edit_prompt_new_name(controller, keyboard_type);
}

// Gets the colors, model and emblem of a cached profile by its file index, or null if it is not cached.
// @retail 0x24a64d
void *c_profile_selection_list_base::profile_list_get_appearance(long file_index)
{
	long count;
	s_profile_list_cached_entry *entries = (s_profile_list_cached_entry *)get_companion_entries(&count);
	void *result = 0;
	for (long i = 0; i < count; ++i)
	{
		if (entries[i].profile_index == file_index)
		{
			result = entries[i].settings.colors;
			break;
		}
	}
	return result;
}

/* What the list's data pool holds for one row: the file index of a saved profile, or NONE for the row that creates
   a profile. The cache calls the same number profile_index. */
struct s_profile_list_datum
{
	short salt;
	byte unknown02[2];
	long file_index;
};

// Gets the cached copy of the focused profile, or null on the row for a new profile or without a copy.
// @retail 0x24a763
s_profile_list_cached_entry *profile_list_get_focused_entry(c_profile_selection_list_base *list)
{
	s_profile_list_cached_entry *result = 0;
	s_profile_list_datum *datum = (s_profile_list_datum *)record_pool_lookup(list->data, list->get_focused_datum());
	if (datum && datum->file_index != NONE)
	{
		long count;
		s_profile_list_cached_entry *entries = (s_profile_list_cached_entry *)list->get_companion_entries(&count);
		for (long i = 0; i < count; ++i)
		{
			if (entries[i].profile_index == datum->file_index)
			{
				result = &entries[i];
				break;
			}
		}
	}
	return result;
}

// Chooses the heading of the sign-in screen: one text while the machine is in a party, another without a party
// or once it starts leaving.
// @retail 0x24a7bf
void c_profile_mode_screen::on_loaded()
{
	c_label_widget_base *text = (c_label_widget_base *)find_child(_ui_widget_label, _profile_mode_heading_label, true);
	long index;
	if (network_session_manager_has_active_party())
		index = _profile_mode_heading_in_party;
	else
		index = _profile_mode_heading_no_party;
	widget_text_show_block_string(_profile_mode_heading_strings, index, text);
	c_ui_screen::on_loaded();
}

// Tells whether the row for a new profile has the focus. Without a focused row the last answer stands.
// @retail 0x24a855
bool c_profile_select_screen::profile_select_is_new_entry()
{
	s_profile_list_datum *datum = (s_profile_list_datum *)record_pool_lookup(profile_choices.data,
		profile_choices.get_focused_datum());
	if (datum)
		return is_new_entry_focused = datum->file_index == NONE;
	return is_new_entry_focused;
}

// Returns the focused profile's cache entry and saves a copy.
// Returns the saved copy if the focused row has no cached profile or no row has focus.
// @retail 0x24a828
s_profile_list_cached_entry *c_profile_select_screen::profile_select_get_current_entry()
{
	s_profile_list_cached_entry *result = profile_list_get_focused_entry(&profile_choices);
	if (result)
		selected = *result;
	else
		result = &selected;
	return result;
}

// Shows a profile's name, colors and emblem in its item, or the text of the row for a new profile.
// @retail 0x24a09b
void c_profile_selection_list_base::bind_item_row(c_ui_widget *item, long unused)
{
	long datum_index = ((c_ui_list_entry *)item)->datum_index;
	if (datum_index != NONE)
	{
		c_label_widget_base *text = (c_label_widget_base *)item->find_child(_ui_widget_label, 0, false);
		s_profile_list_datum *datum = &((s_profile_list_datum *)data->data)[datum_index & k_record_pool_index_mask];
		if (text)
		{
			s_widget_item item_contents;
			if (datum->file_index == NONE)
			{
				item_contents.shows_placeholder = true;
				item_contents.flags = k_widget_item_has_placeholder_flag;
				text->widget_text_set_from_screen(_text_new_profile);
				text->is_visible = true;
			}
			else
			{
				void const *appearance = profile_list_get_appearance(datum->file_index);
				item_contents.display_text = (long)profile_list_get_display_name(datum->file_index,
					online_can_sign_in_automatically());
				item_contents.flags |= k_widget_item_has_text_flag;
				if (appearance)
				{
					memcpy(item_contents.appearance, appearance, sizeof(item_contents.appearance));
					item_contents.flags |= k_widget_item_has_appearance_flag;
				}
				text->is_visible = false;
			}
			widget_populate_item_groups(&item_contents, item, 1);
		}
	}
}

// Gets the name to show for a cached profile. With append_gamertag, up to 14 characters of its gamertag
// follow in parentheses if it has one.
// @retail 0x24a691
word const *c_profile_selection_list_base::profile_list_get_display_name(long file_index, bool append_gamertag)
{
	long count;
	s_profile_list_cached_entry *entries = (s_profile_list_cached_entry *)get_companion_entries(&count);
	word const *result = (word const *)L"";
	for (long i = 0; i < count; ++i)
	{
		if (entries[i].profile_index == file_index)
		{
			if (append_gamertag && entries[i].settings.gamertag[0])
			{
				word suffix[k_saved_gamertag_capacity] = { 0 };
				ascii_string_to_unicode((char const *)entries[i].settings.gamertag, suffix, NUMBEROF(suffix) - 1);
				long maximum_length = NUMBEROF(entries[i].display_name) - 1;
				unicode_string_copy(entries[i].display_name, entries[i].settings.name, maximum_length);
				wcsncat((wchar_t *)entries[i].display_name, L" (", maximum_length);
				wcsncat((wchar_t *)entries[i].display_name, (wchar_t *)suffix, maximum_length);
				wcsncat((wchar_t *)entries[i].display_name, L")", maximum_length);
				entries[i].display_name[maximum_length] = 0;
				result = entries[i].display_name;
			}
			else
				result = entries[i].settings.name;
			break;
		}
	}
	return result;
}

bool player_profile_load(long file_index, s_player_profile_settings *settings);

// Brings the cached profiles in line with the rows on show. Entries of rows that are gone are freed, and the
// profiles of new rows are read into free ones. The profile being edited is copied from the edit each time. A
// profile that cannot be read keeps empty settings and the name of its file.
// @retail 0x24a52b
void c_profile_selection_list_base::refresh_cached_records()
{
	long count;
	s_profile_list_cached_entry *entries = (s_profile_list_cached_entry *)get_companion_entries(&count);
	long capacity = count;
	long pending_file_indices[k_profile_row_limit];
	array_fill_sixteen_longs(pending_file_indices, NONE);

	/* the profiles of the rows on show */
	long i = 0;
	for (c_ui_widget *item = child; item && i < k_profile_row_limit; item = item->next, ++i)
	{
		long datum_index = ((c_ui_list_entry *)item)->datum_index;
		if (datum_index != NONE)
		{
			s_profile_list_datum *datum = (s_profile_list_datum *)record_pool_lookup(data, datum_index);
			if (datum)
				pending_file_indices[i] = datum->file_index;
		}
	}

	/* Cross off profiles already in the cache. Free the other entries, including the one being edited. */
	for (i = 0; i < count; ++i)
	{
		long index = entries[i].profile_index;
		long j;
		for (j = 0; j < k_profile_row_limit; ++j)
		{
			if (index == pending_file_indices[j] && index != g_window_manager.profile_edit.profile_index)
			{
				pending_file_indices[j] = NONE;
				break;
			}
		}
		if (j == k_profile_row_limit && index != NONE)
			entries[i].profile_index = NONE;
	}

	/* Fill the free entries from the files still on the list or from the current edit. */
	for (i = 0; i < k_profile_row_limit; ++i)
	{
		long index = pending_file_indices[i];
		if (index != NONE)
		{
			long j;
			for (j = 0; j < capacity; ++j)
				if (entries[j].profile_index == NONE)
					break;
			if (j >= 0 && j < capacity)
			{
				s_profile_list_cached_entry *entry = entries + j;
				entry->profile_index = index;
				s_player_profile_settings *settings = &entry->settings;
				if (index == g_window_manager.profile_edit.profile_index)
					*settings = g_window_manager.profile_edit.settings;
				else if (!player_profile_load(index, settings))
				{
					memset(settings, 0, sizeof(*settings));
					// As in the original, the title terminator at index 127 falls past the 32-word name.
					saved_game_copy_file_title(entry->profile_index, entry->settings.name);
				}
			}
		}
	}
}

// Creates the list with room for all saved profiles and the row for creating a new one.
// @retail 0x249f0d abstract
c_profile_selection_list_base::c_profile_selection_list_base(word user_flags) :
	c_list_widget_with_items(user_flags),
	requires_online_sign_in(0),
	is_edit_mode(false),
	is_delete_pending(false),
	previous_edit_index(NONE),
	selection_callback(this, (list_item_method)&c_profile_selection_list_base::profile_list_on_selection)
{
	data = user_interface_data_new("player profile list", k_saved_game_location_count + 1, sizeof(s_profile_list_datum));
	record_pool_activate(data);
	delegate_register(&item_handlers, &selection_callback);
}

// Rebuilds the rows and clears the profile cache. Sign-in skips profiles in use except for built-in profiles.
// The first row offers to create a profile unless the machine is in a party it has not begun to leave.
// @retail 0x24a190
void profile_list_rebuild(void *profile_selection)
{
	c_profile_selection_list_base *list = (c_profile_selection_list_base *)profile_selection;
	record_pool_release_all(list->data);
	list_detach_children(list);

	bool include_builtin = !list->is_edit_mode;
	word file_count = k_saved_game_location_count;
	long file_indices[k_saved_game_location_count];
	long row_index = 0;
	long i = 0;
	c_ui_list_entry *items = (c_ui_list_entry *)list->get_item_data();
	long item_count = list->get_item_count();
	saved_game_list_by_type(list->get_controller_index(), _saved_game_type_profile, &file_count, file_indices,
		include_builtin);
	/* the row for a new profile */
	if (!network_session_manager_has_active_party())
	{
		long datum_index = record_pool_allocate(list->data);
		((s_profile_list_datum *)list->data->data)[datum_index & k_record_pool_index_mask].file_index = NONE;
		if (item_count > 0)
			list->add_child(&items[0]);
		row_index = 1;
	}
	/* the saved profiles */
	for (; i < file_count; ++i)
	{
		if (list->is_edit_mode || !player_slot_profile_in_use(file_indices[i]))
		{
			long datum_index = record_pool_allocate(list->data);
			((s_profile_list_datum *)list->data->data)[datum_index & k_record_pool_index_mask].file_index = file_indices[i];
			if (row_index < item_count)
				list->add_child(&items[row_index]);
			++row_index;
		}
	}
	{
		long entry_count;
		s_profile_list_cached_entry *entries = (s_profile_list_cached_entry *)list->get_companion_entries(&entry_count);
		for (long entry_index = 0; entry_index < entry_count; ++entry_index)
		{
			entries[entry_index].profile_index = NONE;
			memset(&entries[entry_index].settings, 0, sizeof(entries[entry_index].settings));
		}
	}
	list_assign_initial_records((c_widget *)list);
}

extern long g_profile_pending_delete_index;
bool __stdcall online_find_automatic_signin_user(long controller, XONLINE_USER *user, char const *gamertag);
bool online_user_requires_passcode(XONLINE_USER const *user);

// Acts on the row that the player chose. The row for a new profile asks for a name. A saved profile opens its
// actions in edit mode and signs in otherwise. Online sign-in may require an account or passcode and stops if the
// network is down. A profile that cannot be read can be deleted.
// @retail 0x24a30e
void c_profile_selection_list_base::profile_list_on_selection(s_widget_event_header **controller, long *datum_index)
{
	s_profile_list_datum *datum = (s_profile_list_datum *)record_pool_lookup(data, *datum_index);
	if (datum)
	{
		/* the row for a new profile */
		if (datum->file_index == NONE)
		{
			if (profile_list_prompt_new_name((*controller)->controller_index) && !is_edit_mode)
				window_manager_go_back(get_screen_channel(), get_screen_window_slot());
		}
		else
		{
			s_player_profile_settings settings;
			if (player_profile_load(datum->file_index, &settings))
			{
				// Editing opens the profile actions without signing in.
				if (is_edit_mode)
				{
					s_screen_parameters actions_parameters;
					actions_parameters.unused0c = 0;
					profile_edit_begin((*controller)->controller_index, &settings, datum->file_index);
					screen_parameters_initialize(&actions_parameters, 0, 0,
						1 << (*controller)->controller_index, _window_channel_submenu, k_window_channel_shared_window,
						(long)actions_screen_load_profile);
					c_ui_screen *screen = actions_parameters.load(&actions_parameters);
					if (screen)
					{
						((c_actions_screen *)screen)->mode = _actions_screen_profile;
						((c_actions_screen *)screen)->list.mode = _actions_screen_profile;
					}
				}
				else
				{
					/* Remember the chosen profile before handing sign-in to the account picker or passcode screen. */
					s_player_slot_profile *player_slot = player_slot_profile_get((*controller)->controller_index);
					player_slot->initialize((*controller)->controller_index);
					player_slot->load_profile(datum->file_index);
					global_preferences_set_profile_name((*controller)->controller_index,
						(wchar_t const *)settings.name);
					if (requires_online_sign_in)
					{
						if (transport_is_started())
						{
							// A matching gamertag can skip the account picker.
							// The profile stores the account name as bytes. The lookup takes a narrow string.
							XONLINE_USER matched_user = {0};
							if (online_find_automatic_signin_user((*controller)->controller_index, &matched_user,
								(char const *)settings.gamertag))
							{
								player_slot->user = matched_user;
							}
							else
							{
								s_screen_parameters sign_in_parameters;
								sign_in_parameters.unused0c = 0;
								screen_parameters_initialize(&sign_in_parameters,
									k_screen_skips_history_flag | k_screen_clears_history_flag, 0,
									1 << (*controller)->controller_index, _window_channel_submenu,
									k_window_channel_shared_window, (long)online_open_account_picker);
								sign_in_parameters.load(&sign_in_parameters);
								return;
							}
							// Automatic sign-in still checks whether a passcode is required.
							if (online_user_requires_passcode(&matched_user))
							{
								s_screen_parameters sign_in_parameters;
								sign_in_parameters.unused0c = 0;
								screen_parameters_initialize(&sign_in_parameters,
									k_screen_skips_history_flag | k_screen_clears_history_flag, 0,
									1 << (*controller)->controller_index, _window_channel_submenu,
									k_window_channel_shared_window, (long)passcode_screen_load);
								sign_in_parameters.load(&sign_in_parameters);
								return;
							}
						}
						else
						{
							window_manager_go_back(get_screen_channel(), get_screen_window_slot());
							return;
						}
					}
					// Offline and online sign-in share the same slot.
					player_slot->sign_in(0);
					window_manager_go_back(get_screen_channel(), get_screen_window_slot());
				}
			}
			else
			{
				// As in the original, cancel has no callback and leaves both deletion markers set.
				g_profile_pending_delete_index = datum->file_index;
				is_delete_pending = true;
				dialog_choice_show(_window_channel_dialog, _dialog_unreadable_profile, k_window_channel_shared_window,
					1 << (*controller)->controller_index, dialog_callback_delete_unreadable_profile, 0, 0);
			}
		}
	}
}

// Focuses the profile remembered by name for this controller, if found. The lookup skips memory units.
// @retail 0x249fcc
void profile_list_focus_preferred(c_profile_selection_list_base *profile_selection)
{
	long preferred_index;
	c_profile_selection_list_base *list = profile_selection;
	global_preferences_get_profile_index(&preferred_index, list->get_controller_index());
	if (NONE != (long)preferred_index)
	{
		s_list_item_iterator item_iterator;
		item_iterator.iterator.data = list->data;
		item_iterator.iterator.index = NONE;
		item_iterator.iterator.datum_index = NONE;
		while (list_item_iterator_next(&item_iterator))
		{
			byte *datum = item_iterator.item;
			if (((s_profile_list_datum *)datum)->file_index == preferred_index)
			{
				list->select_datum(item_iterator.iterator.datum_index);
				break;
			}
		}
	}
}

// Restores the focus of the screen, then focuses the profile remembered for the controller.
// @retail 0x24a80d
void c_profile_select_screen::restore_focus(s_screen_focus *focus)
{
	c_ui_screen::restore_focus(focus);
	profile_list_focus_preferred(&profile_choices);
}

// Shows this model with the profile's colors and emblem if it matches the profile.
// Hides it for a different model or the new profile row. The screen calls this once per model.
// @retail 0x24a7ec
void profile_select_update_model(dword const *appearance, c_ui_model_view *widget, long model_index, bool is_new_entry)
{
	if (widget)
	{
		if (is_new_entry)
			widget->is_visible = false;
		else
			model_widget_show_player(widget, appearance, model_index);
	}
}

struct s_player_profile;
void player_profile_get_furthest_level(s_player_profile *profile, long *best_map_id, long *best_difficulty);

// Shows the profile's name, model, colors, thumbstick layout and button layout.
// Shows the difficulty of the furthest completed map and the next map's name, or the last map at the end.
// The row for a new profile shows the default texts and no model.
// @retail 0x24a886
void c_profile_select_screen::update_tree()
{
	c_ui_widget::update_tree();
	bool is_new_entry = profile_select_is_new_entry();
	s_profile_list_cached_entry *entry = profile_select_get_current_entry();
	/* An s_player_appearance: the colors, model and emblem, which start at the first color. The address is worked
	   out in bytes to match the original's code. */
	dword player_appearance[sizeof(s_player_appearance) / sizeof(dword)];
	memcpy(player_appearance, (byte *)entry + offsetof(s_profile_list_cached_entry, settings.colors),
		sizeof(player_appearance));
	s_widget_item item_contents;
	if (is_new_entry)
	{
		item_contents.shows_placeholder = true;
		item_contents.flags = k_widget_item_has_placeholder_flag;
	}
	else
	{
		item_contents.display_text = (long)entry->settings.name;
		memcpy(item_contents.appearance, player_appearance, sizeof(player_appearance));
		item_contents.flags = k_widget_item_has_text_flag | k_widget_item_has_appearance_flag;
	}
	widget_populate_item_groups(&item_contents, this, 1);
	set_child_visible(_ui_widget_label, _profile_hidden_label, false);

	/* the thumbstick layout */
	c_label_widget_base *text = (c_label_widget_base *)find_child(_ui_widget_label, _profile_stick_layout_label, false);
	if (text)
	{
		long shown_id = _string_id_default;
		if (!is_new_entry)
		{
			switch (entry->settings.thumbstick_layout)
			{
			case _stick_layout_default:
				shown_id = _string_id_default;
				break;
			case _stick_layout_swapped:
				shown_id = _text_stick_layout_swapped;
				break;
			case _stick_layout_look_sideways_on_left:
				shown_id = _text_stick_layout_look_sideways_on_left;
				break;
			case _stick_layout_look_sideways_on_right:
				shown_id = _text_stick_layout_look_sideways_on_right;
				break;
			default:
				shown_id = _string_id_none;
				break;
			}
		}
		text->widget_text_set_from_screen(shown_id);
		text->is_visible = true;
	}

	/* the button layout */
	text = (c_label_widget_base *)find_child(_ui_widget_label, _profile_button_layout_label, false);
	if (text)
	{
		long shown_id = _string_id_default;
		if (!is_new_entry)
		{
			switch (entry->settings.button_layout)
			{
			case _button_layout_default:
				shown_id = _string_id_default;
				break;
			case _button_layout_swapped_triggers:
				shown_id = _text_button_layout_swapped_triggers;
				break;
			case _button_layout_melee_on_left_trigger:
				shown_id = _text_button_layout_melee_on_left_trigger;
				break;
			case _button_layout_melee_on_right_stick:
				shown_id = _text_button_layout_melee_on_right_stick;
				break;
			default:
				shown_id = _string_id_none;
				break;
			}
		}
		text->widget_text_set_from_screen(shown_id);
		text->is_visible = true;
	}

	// The preview reads the same profile twice, once for the next map and once for difficulty.
	// The file and menu views share the furthest_levels array.
	text = (c_label_widget_base *)find_child(_ui_widget_label, _profile_map_label, false);
	if (text)
	{
		if (!is_new_entry)
		{
			// Both progress queries take the file view of the cached menu settings.
			long map_id, unused_difficulty;
			player_profile_get_furthest_level((s_player_profile *)&entry->settings, &map_id, &unused_difficulty);
			if (map_id != level_last_campaign_map(k_main_campaign_id))
			{
				map_id = level_next_campaign_map(k_main_campaign_id, map_id);
			}
			if (map_id != NONE)
			{
				s_campaign_level_entry *level = level_find_campaign_definition(map_id);
				if (level)
				{
					word *level_name = (word *)level_get_campaign_name(level);
					text->widget_get_text()->set_text(level_name);
					goto level_text_done;
				}
			}
		}
		long default_string_handle = widget_text_get_definition(text)->string_handle;
		text->widget_text_set_from_screen(default_string_handle);
	}
level_text_done:

	/* The hardest difficulty on which the furthest map was completed, or normal without progress. */
	text = (c_label_widget_base *)find_child(_ui_widget_label, _profile_difficulty_label, false);
	if (text)
	{
		long shown_id = _text_difficulty_normal;
		if (!is_new_entry)
		{
			long unused_map_id, difficulty;
			player_profile_get_furthest_level((s_player_profile *)&entry->settings, &unused_map_id, &difficulty);
			switch (difficulty)
			{
			case _game_difficulty_easy:
				shown_id = _text_difficulty_easy;
				break;
			case _game_difficulty_normal:
				shown_id = _text_difficulty_normal;
				break;
			case _game_difficulty_heroic:
				shown_id = _text_difficulty_heroic;
				break;
			case _game_difficulty_legendary:
				shown_id = _text_difficulty_legendary;
				break;
			}
		}
		text->widget_text_set_from_screen(shown_id);
	}
	set_child_visible(_ui_widget_image, _profile_new_image, is_new_entry);
	/* One preview widget for each model */
	profile_select_update_model(player_appearance, (c_ui_model_view *)find_child(_ui_widget_model, 0, false),
		_profile_model_first, is_new_entry);
	profile_select_update_model(player_appearance, (c_ui_model_view *)find_child(_ui_widget_model, 1, false),
		_profile_model_second, is_new_entry);
}
