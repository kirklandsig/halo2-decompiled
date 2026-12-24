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

// @flags /O1 /Oi /Gr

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

// Chooses a profile creation mode from the list mode and active players, then prompts for a name.
// @retail 0x24a2e7
bool c_profile_selection_list_base::profile_list_prompt_new_name(long controller)
{
	long type = 0;
	if (!is_edit_mode)
		type = player_slot_count_active() ? 2 : 1;
	return profile_edit_prompt_new_name(controller, type);
}

// Finds the cached player appearance by profile file index, or returns null if absent.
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

struct s_profile_list_datum
{
	long field_00;
	long index;
};

// Finds the cached profile for the focused row or returns null if no saved profile is selected.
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

// Checks whether the new profile item has focus and keeps the last result if no item has focus.
// @retail 0x24a855
bool c_profile_select_screen::profile_select_is_new_entry()
{
	s_profile_list_datum *datum = (s_profile_list_datum *)record_pool_lookup(profile_choices.data, profile_choices.get_focused_datum());
	if (datum)
		return is_new_entry_focused = datum->index == NONE;
	return is_new_entry_focused;
}

// Caches and returns the focused profile entry, falling back to the cached copy when focus is absent.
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

// Builds the display name for a profile entry, optionally appending its tag in parentheses.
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

// Lists saved profiles and lets a controller select one for sign-in or editing.
// @retail 0x249f0d abstract
c_profile_selection_list_base::c_profile_selection_list_base(word arg_0) :
	c_list_widget_with_items(arg_0),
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

void list_detach_children(c_ui_item_list *arg_0);
void __stdcall saved_game_list_by_type(long arg_0, long arg_1, word *arg_2, long *arg_3, bool arg_4);
bool player_slot_profile_in_use(long arg_0);

// Lists eligible saved profiles, adds the new profile option when allowed and clears the preview cache.
// @retail 0x24a190
void profile_list_rebuild(void *arg_0)
{
	c_profile_selection_list_base *local_0 = (c_profile_selection_list_base *)arg_0;
	record_pool_release_all(local_0->data);
	list_detach_children(local_0);
	bool local_1 = !local_0->is_edit_mode;
	word local_2 = 0x1000;
	long local_3[0x1000];
	long local_4 = 0;
	long local_5 = 0;
	c_ui_list_entry *local_6 = (c_ui_list_entry *)local_0->get_item_data();
	long local_7 = local_0->get_item_count();
	saved_game_list_by_type(local_0->get_controller_index(), 0, &local_2, local_3, local_1);
	if (!network_session_manager_session_unready())
	{
		long local_8 = record_pool_allocate(local_0->data);
		((s_profile_list_datum *)local_0->data->data)[local_8 & 0xffff].index = NONE;
		if (local_7 > 0)
			local_0->add_child(&local_6[0]);
		local_4 = 1;
	}
	for (; local_5 < local_2; ++local_5)
	{
		if (local_0->is_edit_mode || !player_slot_profile_in_use(local_3[local_5]))
		{
			long local_8 = record_pool_allocate(local_0->data);
			((s_profile_list_datum *)local_0->data->data)[local_8 & 0xffff].index = local_3[local_5];
			if (local_4 < local_7)
				local_0->add_child(&local_6[local_4]);
			++local_4;
		}
	}
	{
		long local_11;
		s_profile_list_cached_entry *local_9 = (s_profile_list_cached_entry *)local_0->get_items(&local_11);
		for (long local_10 = 0; local_10 < local_11; ++local_10)
		{
			local_9[local_10].index = NONE;
			memset((byte *)&local_9[local_10] + 4, 0, 0x1e0);
		}
	}
	list_assign_initial_records((c_widget *)local_0);
}

extern long g_profile_pending_delete_index;
bool transport_is_started();
void global_preferences_set_profile_name(long arg_0, wchar_t const *arg_1);
bool __stdcall online_find_automatic_signin_user(long arg_0, XONLINE_USER *arg_1, char const *arg_2);
bool online_user_requires_passcode(XONLINE_USER const *arg_0);
c_ui_screen *__stdcall actions_screen_load_profile(s_screen_parameters *arg_0);
c_ui_screen *__stdcall passcode_screen_load(s_screen_parameters *arg_0);
c_ui_screen *__stdcall online_open_account_picker(s_screen_parameters *arg_0);
bool __stdcall dialog_callback_delete_unreadable_profile(long arg_0);

// Starts profile creation, editing or sign-in for the chosen item and offers to delete an unreadable save.
// @retail 0x24a30e
void c_profile_selection_list_base::profile_list_on_selection(s_controller_reference **arg_0, long *arg_1)
{
	s_profile_list_datum *local_0 = (s_profile_list_datum *)record_pool_lookup(data, *arg_1);
	if (local_0)
	{
		if (local_0->index == NONE)
		{
			if (profile_list_prompt_new_name((*arg_0)->controller_index) && !is_edit_mode)
				window_manager_go_back(v11(), v12());
		}
		else
		{
			s_player_profile_settings local_1;
			if (player_profile_load(local_0->index, &local_1))
			{
				if (is_edit_mode)
				{
					s_screen_parameters local_2;
					local_2.field_c = 0;
					profile_edit_begin((*arg_0)->controller_index, &local_1, local_0->index);
					screen_parameters_initialize((s_message *)&local_2, 0, 0, 1 << (*arg_0)->controller_index, 3, 4, (long)actions_screen_load_profile);
					c_ui_screen *local_3 = local_2.load(&local_2);
					if (local_3)
					{
						*(long *)((byte *)local_3 + 0x614) = 0;
						*(long *)((byte *)local_3 + 0x6a0) = 0;
					}
				}
				else
				{
					s_player_slot_profile *local_4 = player_slot_profile_get((*arg_0)->controller_index);
					local_4->initialize((*arg_0)->controller_index);
					local_4->set_profile_index(local_0->index);
					global_preferences_set_profile_name((*arg_0)->controller_index, (wchar_t const *)local_1.name);
					if (requires_online_sign_in)
					{
						if (transport_is_started())
						{
							XONLINE_USER local_5 = {0};
							if (online_find_automatic_signin_user((*arg_0)->controller_index, &local_5, (char const *)&local_1 + 0x48))
							{
								local_4->user = local_5;
							}
							else
							{
								s_screen_parameters local_6;
								local_6.field_c = 0;
								screen_parameters_initialize((s_message *)&local_6, 6, 0, 1 << (*arg_0)->controller_index, 3, 4, (long)online_open_account_picker);
								local_6.load(&local_6);
								return;
							}
							if (online_user_requires_passcode(&local_5))
							{
								s_screen_parameters local_6;
								local_6.field_c = 0;
								screen_parameters_initialize((s_message *)&local_6, 6, 0, 1 << (*arg_0)->controller_index, 3, 4, (long)passcode_screen_load);
								local_6.load(&local_6);
								return;
							}
						}
						else
						{
							window_manager_go_back(v11(), v12());
							return;
						}
					}
					local_4->sign_in(0);
					window_manager_go_back(v11(), v12());
				}
			}
			else
			{
				g_profile_pending_delete_index = local_0->index;
				is_delete_pending = true;
				dialog_choice_show(1, 0x77, 4, 1 << (*arg_0)->controller_index, dialog_callback_delete_unreadable_profile, 0, 0);
			}
		}
	}
}

void global_preferences_get_profile_index(long *arg_1, long arg_0);

// Selects the saved profile remembered for this controller if it appears in the list.
// @retail 0x249fcc
void profile_list_focus_preferred(c_profile_selection_list_base *arg_0)
{
	long local_1;
	c_profile_selection_list_base *local_0 = arg_0;
	global_preferences_get_profile_index(&local_1, local_0->get_controller_index());
	if (NONE != (long)local_1)
	{
		s_list_item_iterator local_2;
		local_2.iterator.data = local_0->data;
		local_2.iterator.index = NONE;
		local_2.iterator.datum_index = NONE;
		while (list_item_iterator_next(&local_2))
		{
			byte *local_3 = local_2.item;
			if (((s_profile_list_datum *)local_3)->index == local_1)
			{
				local_0->select_datum(local_2.iterator.datum_index);
				break;
			}
		}
	}
}

// @retail 0x24a80d
void c_profile_select_screen::v25(s_screen_focus *arg_0)
{
	c_ui_screen::v25(arg_0);
	profile_list_focus_preferred(&profile_choices);
}

void model_widget_show_player(c_ui_model_view *widget, dword const *appearance, long type);

// Shows the selected profile colors and emblem on its model and hides the model for the new profile row.
// @retail 0x24a7ec
void profile_select_update_model(dword const *arg_0, c_ui_model_view *arg_1, long arg_2, bool arg_3)
{
	if (arg_1)
	{
		if (arg_3)
			arg_1->is_visible = false;
		else
			model_widget_show_player(arg_1, arg_0, arg_2);
	}
}

struct s_player_profile;
struct s_entry_b;
struct s_localized_name;
void player_profile_get_highest_key(s_player_profile *arg_0, long *arg_1, long *arg_2);
long level_last_campaign_map(long arg_0);
long level_next_campaign_map(long arg_0, long arg_1);
s_entry_b *level_find_campaign_definition(long arg_0);
wchar_t *localized_name_get(s_localized_name *arg_0);
s_text_block *widget_text_get_definition(c_ui_widget *arg_0);

// @retail 0x24a886
void c_profile_select_screen::v3()
{
	c_ui_widget::v3();
	bool local_0 = profile_select_is_new_entry();
	s_profile_list_cached_entry *local_1 = profile_select_get_current_entry();
	dword local_2[4];
	memcpy(local_2, local_1->appearance, sizeof(local_2));
	s_widget_item local_3;
	if (local_0)
	{
		local_3.shows_placeholder = true;
		local_3.flags = 0x20;
	}
	else
	{
		local_3.display_text = (long)local_1->base_name;
		memcpy(local_3.appearance, local_2, sizeof(local_2));
		local_3.flags = 3;
	}
	widget_populate_item_groups(&local_3, this, 1);
	set_child_value6e(6, 3, false);
	c_label_widget_base *local_4 = (c_label_widget_base *)find_child(6, 4, false);
	if (local_4)
	{
		long local_5 = 0x7000001;
		if (!local_0)
		{
			switch (((byte *)local_1)[0x105])
			{
			case 0: local_5 = 0x7000001; break;
			case 1: local_5 = 0x80002f5; break;
			case 2: local_5 = 0x60002f6; break;
			case 3: local_5 = 0xf0002f7; break;
			default: local_5 = 0; break;
			}
		}
		local_4->widget_text_set_from_screen(local_5);
		local_4->is_visible = true;
	}
	local_4 = (c_label_widget_base *)find_child(6, 5, false);
	if (local_4)
	{
		long local_5 = 0x7000001;
		if (!local_0)
		{
			switch (((byte *)local_1)[0x104])
			{
			case 0: local_5 = 0x7000001; break;
			case 1: local_5 = 0x90003e4; break;
			case 2: local_5 = 0x50003e5; break;
			case 3: local_5 = 0xb0003e6; break;
			default: local_5 = 0; break;
			}
		}
		local_4->widget_text_set_from_screen(local_5);
		local_4->is_visible = true;
	}
	local_4 = (c_label_widget_base *)find_child(6, 6, false);
	if (local_4)
	{
		if (!local_0)
		{
			long local_5, local_6;
			player_profile_get_highest_key((s_player_profile *)((byte *)local_1 + 4), &local_5, &local_6);
			if (local_5 != level_last_campaign_map(1))
				local_5 = level_next_campaign_map(1, local_5);
			if (local_5 != NONE)
			{
				s_entry_b *local_7 = level_find_campaign_definition(local_5);
				if (local_7)
				{
					word *local_8 = (word *)localized_name_get((s_localized_name *)local_7);
					local_4->widget_get_text_buffer()->set_text(local_8);
					goto local_9;
				}
			}
		}
		long local_10 = widget_text_get_definition(local_4)->string_handle;
		local_4->widget_text_set_from_screen(local_10);
	}
local_9:
	local_4 = (c_label_widget_base *)find_child(6, 7, false);
	if (local_4)
	{
		long local_5 = 0x60000b8;
		if (!local_0)
		{
			long local_6, local_7;
			player_profile_get_highest_key((s_player_profile *)((byte *)local_1 + 4), &local_6, &local_7);
			switch (local_7)
			{
			case 0: local_5 = 0x400028e; break;
			case 1: local_5 = 0x60000b8; break;
			case 2: local_5 = 0x600028f; break;
			case 3: local_5 = 0x9000290; break;
			}
		}
		local_4->widget_text_set_from_screen(local_5);
	}
	set_child_value6e(8, 6, local_0);
	profile_select_update_model(local_2, (c_ui_model_view *)find_child(7, 0, false), 0, local_0);
	profile_select_update_model(local_2, (c_ui_model_view *)find_child(7, 1, false), 1, local_0);
}
