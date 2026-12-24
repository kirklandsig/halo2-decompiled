// @flags /O1 /Oi /Gr
/* The list of saved profiles, from which a controller signs in or picks a profile to edit, and the screen
   that shows the focused profile's settings and appearance beside that list. */

#include "base_definitions.h"
#include "window_channels.h"
#include "screen_widgets.h"
#include "data_array.h"
#include "player_slot_sign_in.h"
#include "dialog_screens.h"
#include "ui_widget_base.h"
#include "settings_and_options_screens.h"
#include "loop_allocator.h"
#include <wchar.h>
#include <string.h>

/* A saved profile as the list keeps it while an item shows it: the profile's file index, a copy of its
   settings (0x1e0 bytes from byte 4 on) and the name as it is displayed. */
struct s_profile_list_cached_entry
{
	long index;
	byte field_04[8];
	word base_name[32];
	char gamertag[16];
	byte field_5c[0x11c - 0x5c];
	byte appearance[0x1e4 - 0x11c];
	word display_name[50];
};

short player_slot_count_active(void);
bool profile_edit_prompt_new_name(long controller, long type);

// Opens the keyboard to name a new profile. In edit mode, type 0 assigns it to the controller and opens
// its settings. Otherwise, type 1 starts sign-in if no player is active, and type 2 opens settings without
// assigning the profile if a player is already active.
// @retail 0x24a2e7
bool c_profile_selection_list_base::profile_list_prompt_new_name(long controller)
{
	long type = 0;
	if (!is_edit_mode)
		type = player_slot_count_active() ? 2 : 1;
	return profile_edit_prompt_new_name(controller, type);
}

// Gets the colors, model and emblem of a cached profile by its file index, or null if it is not cached.
// @retail 0x24a64d
void *c_profile_selection_list_base::profile_list_get_appearance(long index)
{
	long count;
	s_profile_list_cached_entry *entries = (s_profile_list_cached_entry *)get_items(&count);
	void *result = 0;
	for (long i = 0; i < count; ++i)
	{
		if (entries[i].index == index)
		{
			result = (byte *)&entries[i] + 0x11c;
			break;
		}
	}
	return result;
}

/* Each row stores a profile's file index or NONE for the row that creates a profile. */
struct s_profile_list_datum
{
	long field_00;
	long index;
};

// Gets the cached copy of the focused profile, or null on the row for a new profile or without a copy.
// @retail 0x24a763
s_profile_list_cached_entry *profile_list_get_focused_entry(c_profile_selection_list_base *list)
{
	s_profile_list_cached_entry *result = 0;
	s_profile_list_datum *datum = (s_profile_list_datum *)record_pool_lookup(list->data, list->get_focused_datum());
	if (datum && datum->index != NONE)
	{
		long count;
		s_profile_list_cached_entry *entries = (s_profile_list_cached_entry *)list->get_items(&count);
		for (long i = 0; i < count; ++i)
		{
			if (entries[i].index == datum->index)
			{
				result = &entries[i];
				break;
			}
		}
	}
	return result;
}

bool network_session_manager_session_unready(void);
void widget_text_show_block_string(long block_index, long index, c_label_widget_base *widget);

// Shows the second heading while in a party and the first once the machine starts leaving or has no party.
// @retail 0x24a7bf
void c_profile_mode_screen::v19()
{
	c_label_widget_base *text = (c_label_widget_base *)find_child(6, 1, true);
	long index;
	if (network_session_manager_session_unready())
		index = 1;
	else
		index = 0;
	widget_text_show_block_string(0, index, text);
	c_ui_screen::v19();
}

// Tells whether the row for a new profile has the focus. Without a focused row the last answer stands.
// @retail 0x24a855
bool c_profile_select_screen::profile_select_is_new_entry()
{
	s_profile_list_datum *datum = (s_profile_list_datum *)record_pool_lookup(profile_choices.data, profile_choices.get_focused_datum());
	if (datum)
		return is_new_entry_focused = datum->index == NONE;
	return is_new_entry_focused;
}

// Gets the focused profile and keeps a copy of it, which is the result while no saved profile has the focus.
// @retail 0x24a828
s_profile_list_cached_entry *c_profile_select_screen::profile_select_get_current_entry()
{
	s_profile_list_cached_entry *result = profile_list_get_focused_entry(&profile_choices);
	if (result)
		*(s_profile_list_cached_entry *)&selected = *result;
	else
		result = (s_profile_list_cached_entry *)&selected;
	return result;
}

void unicode_string_copy(word *destination, word const *source, long maximum_count);
void ascii_string_to_unicode(char const *source, word *destination, long maximum_count);

bool online_can_sign_in_automatically();
void widget_populate_item_groups(s_widget_item *items, c_ui_widget *widget, long count);

// Shows a profile's name, colors and emblem in its item, or the text of the row for a new profile.
// @retail 0x24a09b
void c_profile_selection_list_base::v20(c_ui_widget *item, long)
{
	long datum_index = ((c_ui_list_entry *)item)->datum_index;
	if (datum_index != NONE)
	{
		c_label_widget_base *text = (c_label_widget_base *)item->find_child(6, 0, false);
		s_profile_list_datum *datum = &((s_profile_list_datum *)data->data)[datum_index & 0xffff];
		if (text)
		{
			s_widget_item layout;
			if (datum->index == NONE)
			{
				layout.shows_placeholder = true;
				layout.flags = 0x20;
				text->widget_text_set_from_screen(0x12000195);
				text->is_visible = true;
			}
			else
			{
				void const *appearance = profile_list_get_appearance(datum->index);
				layout.display_text = (long)profile_list_get_display_name(datum->index, online_can_sign_in_automatically());
				layout.flags |= 1;
				if (appearance)
				{
					memcpy(layout.appearance, appearance, sizeof(layout.appearance));
					layout.flags |= 2;
				}
				text->is_visible = false;
			}
			widget_populate_item_groups(&layout, item, 1);
		}
	}
}

// Gets the name to show for a cached profile. With append, its gamertag follows in parentheses if it has one.
// @retail 0x24a691
word const *c_profile_selection_list_base::profile_list_get_display_name(long index, bool append)
{
	long count;
	s_profile_list_cached_entry *entries = (s_profile_list_cached_entry *)get_items(&count);
	word const *result = (word const *)L"";
	for (long i = 0; i < count; ++i)
	{
		if (entries[i].index == index)
		{
			if (append && entries[i].gamertag[0])
			{
				word suffix[16] = { 0 };
				ascii_string_to_unicode(entries[i].gamertag, suffix, sizeof(suffix) / sizeof(suffix[0]) - 1);
				long maximum_length = sizeof(entries[i].display_name) / sizeof(entries[i].display_name[0]) - 1;
				unicode_string_copy(entries[i].display_name, entries[i].base_name, maximum_length);
				wcsncat((wchar_t *)entries[i].display_name, L" (", maximum_length);
				wcsncat((wchar_t *)entries[i].display_name, (wchar_t *)suffix, maximum_length);
				wcsncat((wchar_t *)entries[i].display_name, L")", maximum_length);
				entries[i].display_name[maximum_length] = 0;
				result = entries[i].display_name;
			}
			else
				result = entries[i].base_name;
			break;
		}
	}
	return result;
}

void array_fill_sixteen_longs(long *values, long value);
bool player_profile_load(long file_index, s_player_profile_settings *settings);
word *saved_game_copy_file_title(long file_index, word *name);

// Brings the cached profiles in line with the rows on show. Entries of rows that are gone are freed, and the
// profiles of new rows are read into free ones. The profile being edited is copied from the edit each time. A
// profile that cannot be read keeps empty settings and the name of its file.
// @retail 0x24a52b
void c_profile_selection_list_base::v24()
{
	long count;
	s_profile_list_cached_entry *entries = (s_profile_list_cached_entry *)get_items(&count);
	long capacity = count;
	long indices[16];
	array_fill_sixteen_longs(indices, NONE);
	long i = 0;
	for (c_ui_widget *item = child; item && i < 16; item = item->next, ++i)
	{
		long datum_index = ((c_ui_list_entry *)item)->datum_index;
		if (datum_index != NONE)
		{
			s_profile_list_datum *datum = (s_profile_list_datum *)record_pool_lookup(data, datum_index);
			if (datum)
				indices[i] = datum->index;
		}
	}
	for (i = 0; i < count; ++i)
	{
		long index = entries[i].index;
		long j;
		for (j = 0; j < 16; ++j)
		{
			if (index == indices[j] && index != g_window_manager.profile_edit.profile_index)
			{
				indices[j] = NONE;
				break;
			}
		}
		if (j == 16 && index != NONE)
			entries[i].index = NONE;
	}
	for (i = 0; i < 16; ++i)
	{
		long index = indices[i];
		if (index != NONE)
		{
			long j;
			for (j = 0; j < capacity; ++j)
				if (entries[j].index == NONE)
					break;
			if (j >= 0 && j < capacity)
			{
				s_profile_list_cached_entry *entry = entries + j;
				entry->index = index;
				s_player_profile_settings *settings = (s_player_profile_settings *)((byte *)entry + 4);
				if (index == g_window_manager.profile_edit.profile_index)
					*settings = g_window_manager.profile_edit.settings;
				else if (!player_profile_load(index, settings))
				{
					memset(settings, 0, sizeof(*settings));
					saved_game_copy_file_title(entry->index, entry->base_name);
				}
			}
		}
	}
}

// @retail 0x249f0d abstract
c_profile_selection_list_base::c_profile_selection_list_base(word user_flags) :
	c_list_widget_with_items(user_flags),
	requires_online_sign_in(0),
	is_edit_mode(false),
	is_delete_pending(false),
	cached_edit_index(NONE),
	selection_callback(this, (list_item_method)&c_profile_selection_list_base::profile_list_on_selection)
{
	data = user_interface_data_new("player profile list", 0x1001, 8);
	record_pool_activate(data);
	delegate_register(&item_handlers, &selection_callback);
}

void list_detach_children(c_ui_item_list *list);
void __stdcall saved_game_list_by_type(long controller, long type, word *capacity, long *indices, bool include_cached);
bool player_slot_profile_in_use(long profile_index);

// Rebuilds the rows and clears the profile cache. Sign-in includes built-in profiles and skips those in use.
// The first row offers to create a profile unless the machine is in a party it has not begun to leave.
// @retail 0x24a190
void profile_list_rebuild(void *profile_list)
{
	c_profile_selection_list_base *list = (c_profile_selection_list_base *)profile_list;
	record_pool_release_all(list->data);
	list_detach_children(list);
	bool include_cached = !list->is_edit_mode;
	word file_count = 0x1000;
	long file_indices[0x1000];
	long row_index = 0;
	long i = 0;
	c_ui_list_entry *items = (c_ui_list_entry *)list->get_item_data();
	long item_count = list->get_item_count();
	saved_game_list_by_type(list->get_controller_index(), 0, &file_count, file_indices, include_cached);
	if (!network_session_manager_session_unready())
	{
		long datum_index = record_pool_allocate(list->data);
		((s_profile_list_datum *)list->data->data)[datum_index & 0xffff].index = NONE;
		if (item_count > 0)
			list->add_child(&items[0]);
		row_index = 1;
	}
	for (; i < file_count; ++i)
	{
		if (list->is_edit_mode || !player_slot_profile_in_use(file_indices[i]))
		{
			long datum_index = record_pool_allocate(list->data);
			((s_profile_list_datum *)list->data->data)[datum_index & 0xffff].index = file_indices[i];
			if (row_index < item_count)
				list->add_child(&items[row_index]);
			++row_index;
		}
	}
	{
		long entry_count;
		s_profile_list_cached_entry *entries = (s_profile_list_cached_entry *)list->get_items(&entry_count);
		for (long entry_index = 0; entry_index < entry_count; ++entry_index)
		{
			entries[entry_index].index = NONE;
			memset((byte *)&entries[entry_index] + 4, 0, 0x1e0);
		}
	}
	list_assign_initial_records((c_widget *)list);
}

extern long g_profile_pending_delete_index;
bool transport_is_started();
void global_preferences_set_profile_name(long index, wchar_t const *name);
bool __stdcall online_find_automatic_signin_user(long controller, XONLINE_USER *user, char const *name);
bool online_user_requires_passcode(XONLINE_USER const *user);
c_ui_screen *__stdcall actions_screen_load_profile(s_screen_parameters *parameters);
c_ui_screen *__stdcall passcode_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall online_open_account_picker(s_screen_parameters *parameters);
bool __stdcall dialog_callback_delete_unreadable_profile(long controller_index);

// Prompts for a new name, opens profile actions in edit mode or signs in with the selected profile.
// Online sign-in may require an account or passcode and stops if the network is down.
// A profile that cannot be read can be deleted.
// @retail 0x24a30e
void c_profile_selection_list_base::profile_list_on_selection(s_controller_reference **controller, long *item)
{
	s_profile_list_datum *datum = (s_profile_list_datum *)record_pool_lookup(data, *item);
	if (datum)
	{
		if (datum->index == NONE)
		{
			if (profile_list_prompt_new_name((*controller)->controller_index) && !is_edit_mode)
				window_manager_go_back(v11(), v12());
		}
		else
		{
			s_player_profile_settings settings;
			if (player_profile_load(datum->index, &settings))
			{
				if (is_edit_mode)
				{
					s_screen_parameters actions_parameters;
					actions_parameters.field_c = 0;
					profile_edit_begin((*controller)->controller_index, &settings, datum->index);
					screen_parameters_initialize((s_message *)&actions_parameters, 0, 0, 1 << (*controller)->controller_index, 3, 4, (long)actions_screen_load_profile);
					c_ui_screen *screen = actions_parameters.load(&actions_parameters);
					if (screen)
					{
						*(long *)((byte *)screen + 0x614) = 0;
						*(long *)((byte *)screen + 0x6a0) = 0;
					}
				}
				else
				{
					s_player_slot_profile *player_slot = player_slot_profile_get((*controller)->controller_index);
					player_slot->initialize((*controller)->controller_index);
					player_slot->set_profile_index(datum->index);
					global_preferences_set_profile_name((*controller)->controller_index, (wchar_t const *)settings.name);
					if (requires_online_sign_in)
					{
						if (transport_is_started())
						{
							XONLINE_USER online_user = {0};
							if (online_find_automatic_signin_user((*controller)->controller_index, &online_user, (char const *)&settings + 0x48))
							{
								player_slot->user = online_user;
							}
							else
							{
								s_screen_parameters sign_in_parameters;
								sign_in_parameters.field_c = 0;
								screen_parameters_initialize((s_message *)&sign_in_parameters, 6, 0, 1 << (*controller)->controller_index, 3, 4, (long)online_open_account_picker);
								sign_in_parameters.load(&sign_in_parameters);
								return;
							}
							if (online_user_requires_passcode(&online_user))
							{
								s_screen_parameters sign_in_parameters;
								sign_in_parameters.field_c = 0;
								screen_parameters_initialize((s_message *)&sign_in_parameters, 6, 0, 1 << (*controller)->controller_index, 3, 4, (long)passcode_screen_load);
								sign_in_parameters.load(&sign_in_parameters);
								return;
							}
						}
						else
						{
							window_manager_go_back(v11(), v12());
							return;
						}
					}
					player_slot->sign_in(0);
					window_manager_go_back(v11(), v12());
				}
			}
			else
			{
				g_profile_pending_delete_index = datum->index;
				is_delete_pending = true;
				dialog_choice_show(1, 0x77, 4, 1 << (*controller)->controller_index, dialog_callback_delete_unreadable_profile, 0, 0);
			}
		}
	}
}

void global_preferences_get_profile_index(long *profile_index, long controller_index);

// Focuses the profile that this controller used last, if the list has it.
// @retail 0x249fcc
void profile_list_focus_preferred(c_profile_selection_list_base *profile_list)
{
	long preferred_index;
	c_profile_selection_list_base *list = profile_list;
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
			if (((s_profile_list_datum *)datum)->index == preferred_index)
			{
				list->select_datum(item_iterator.iterator.datum_index);
				break;
			}
		}
	}
}

// @retail 0x24a80d
void c_profile_select_screen::v25(s_screen_focus *focus)
{
	c_ui_screen::v25(focus);
	profile_list_focus_preferred(&profile_choices);
}

void model_widget_show_player(c_ui_model_view *widget, dword const *appearance, long type);

// Shows only the matching model with the profile's colors and emblem. The new profile row hides both models.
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
struct s_entry_b;
struct s_localized_name;
void player_profile_get_highest_key(s_player_profile *profile, long *best_key, long *best_index);
long level_last_campaign_map(long campaign_id);
long level_next_campaign_map(long campaign_id, long map_id);
s_entry_b *level_find_campaign_definition(long map_id);
wchar_t *localized_name_get(s_localized_name *definition);
s_text_block *widget_text_get_definition(c_ui_widget *widget);

// Shows the profile's name, model, colors, thumbstick layout (byte 0x105) and button layout (byte 0x104).
// Shows the difficulty of the furthest completed map and the next map's name, or the last map at the end.
// The row for a new profile shows the default texts and no model.
// @retail 0x24a886
void c_profile_select_screen::v3()
{
	c_ui_widget::v3();
	bool is_new_entry = profile_select_is_new_entry();
	s_profile_list_cached_entry *entry = profile_select_get_current_entry();
	dword player_appearance[4];
	memcpy(player_appearance, entry->appearance, sizeof(player_appearance));
	s_widget_item layout;
	if (is_new_entry)
	{
		layout.shows_placeholder = true;
		layout.flags = 0x20;
	}
	else
	{
		layout.display_text = (long)entry->base_name;
		memcpy(layout.appearance, player_appearance, sizeof(player_appearance));
		layout.flags = 3;
	}
	widget_populate_item_groups(&layout, this, 1);
	set_child_value6e(6, 3, false);
	c_label_widget_base *text = (c_label_widget_base *)find_child(6, 4, false);
	if (text)
	{
		long shown_id = 0x7000001;
		if (!is_new_entry)
		{
			switch (((byte *)entry)[0x105])
			{
			case 0: shown_id = 0x7000001; break;
			case 1: shown_id = 0x80002f5; break;
			case 2: shown_id = 0x60002f6; break;
			case 3: shown_id = 0xf0002f7; break;
			default: shown_id = 0; break;
			}
		}
		text->widget_text_set_from_screen(shown_id);
		text->is_visible = true;
	}
	text = (c_label_widget_base *)find_child(6, 5, false);
	if (text)
	{
		long shown_id = 0x7000001;
		if (!is_new_entry)
		{
			switch (((byte *)entry)[0x104])
			{
			case 0: shown_id = 0x7000001; break;
			case 1: shown_id = 0x90003e4; break;
			case 2: shown_id = 0x50003e5; break;
			case 3: shown_id = 0xb0003e6; break;
			default: shown_id = 0; break;
			}
		}
		text->widget_text_set_from_screen(shown_id);
		text->is_visible = true;
	}
	text = (c_label_widget_base *)find_child(6, 6, false);
	if (text)
	{
		if (!is_new_entry)
		{
			long shown_id, unused_result;
			player_profile_get_highest_key((s_player_profile *)((byte *)entry + 4), &shown_id, &unused_result);
			if (shown_id != level_last_campaign_map(1))
				shown_id = level_next_campaign_map(1, shown_id);
			if (shown_id != NONE)
			{
				s_entry_b *campaign_progress = level_find_campaign_definition(shown_id);
				if (campaign_progress)
				{
					word *level_name = (word *)localized_name_get((s_localized_name *)campaign_progress);
					text->widget_get_text_buffer()->set_text(level_name);
					goto level_text_done;
				}
			}
		}
		long default_string_handle = widget_text_get_definition(text)->string_handle;
		text->widget_text_set_from_screen(default_string_handle);
	}
level_text_done:
	text = (c_label_widget_base *)find_child(6, 7, false);
	if (text)
	{
		long shown_id = 0x60000b8;
		if (!is_new_entry)
		{
			long unused_result, campaign_progress;
			player_profile_get_highest_key((s_player_profile *)((byte *)entry + 4), &unused_result, &campaign_progress);
			switch (campaign_progress)
			{
			case 0: shown_id = 0x400028e; break;
			case 1: shown_id = 0x60000b8; break;
			case 2: shown_id = 0x600028f; break;
			case 3: shown_id = 0x9000290; break;
			}
		}
		text->widget_text_set_from_screen(shown_id);
	}
	set_child_value6e(8, 6, is_new_entry);
	profile_select_update_model(player_appearance, (c_ui_model_view *)find_child(7, 0, false), 0, is_new_entry);
	profile_select_update_model(player_appearance, (c_ui_model_view *)find_child(7, 1, false), 1, is_new_entry);
}
