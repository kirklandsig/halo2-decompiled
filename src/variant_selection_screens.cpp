// @flags /O1 /Oi /Gr
/* The screen that lists the variants of one game type, saved and built in, and its list. The screen has three
   modes: to edit variants, to choose one for the lobby, and to choose one and go on to the maps. */

#include "base_definitions.h"
#include "screen_widgets.h"
#include "window_channels.h"
#include "user_interface_lists.h"
#include "ui_widget_base.h"
#include "saved_game_storage.h"

void game_variant_commit_changes();

/* walks over the items of a list (settings_and_options_screens.cpp) */
struct s_list_item_iterator
{
	byte *item;
	s_record_pool_iterator iterator;
};

bool list_item_iterator_next(s_list_item_iterator *iterator);

/* reads the variant chosen last, or a default one, and returns its file index or NONE */
long __stdcall global_preferences_get_game_variant(byte *buffer);
/* copies the variant's display name */
word *saved_game_copy_file_title(long variant, word *buffer);

/* the variant that is deleted once the user confirms, or NONE */
long g_saved_variant_delete_index;

/* An item of the list's data. variant is a file index, or NONE for the item that makes a new variant.
   string_handle is the text that describes the variant. */
struct s_variant_item
{
	short salt;
	short load_status;
	long variant;
	long string_handle;
};

#include "dialog_screens.h"
#include "unicode_characters.h"

bool game_variant_load(long file_index, s_game_variant *variant);
bool __stdcall saved_game_find_free_name(long type, byte *buffer);
long game_variant_create_saved_file(long type, long controller_index, byte *buffer);
void ui_game_variant_build_default(s_game_variant *variant, long type);
void dialog_show_variant_storage_error(long error, word controller_flags);
long saved_game_file_type_from_variant(s_game_variant *variant);
void virtual_keyboard_open_for_variant(long controller, long mode, long type, word *name, long maximum_count);
bool __stdcall session_lobby_set_variant(s_game_variant *variant);
bool __stdcall variant_list_on_delete_confirmed(long controller_index);
c_ui_screen *__stdcall actions_screen_load_game_variant(s_screen_parameters *parameters);
c_ui_screen *__stdcall custom_game_maps_screen_load_coop(s_screen_parameters *parameters);

/* Acts on the chosen item. A variant that can be read goes to the screen that offers to edit, copy or
   delete it (edit mode), on to the choice of a map, or into the lobby. For one that cannot be read the user
   is asked whether to delete it. In edit mode the item without a variant makes a new file with the defaults
   of the game type, and a built-in variant (bit 21 of its file index) a new file with a copy of it; the
   keyboard then asks for the name. */
// @retail 0x2ca284
void c_saved_variant_menu::handle_item(s_controller_reference **controller, long *item)
{
	if (*item == NONE) return;

	s_variant_item *entry = &((s_variant_item *)data->data)[*item & 0xffff];
	byte name[0x100];
	long selected = entry->variant;
	if (selected != NONE && !(is_edit_mode && (bool)(((dword)entry->variant >> 21) & 1)))
	{
		if (entry->load_status != NONE)
		{
			s_game_variant variant;
			if (game_variant_load(selected, &variant))
			{
				s_screen_parameters parameters;
				if (is_edit_mode)
				{
					g_window_manager.edited_variant_file_index = entry->variant;
					g_window_manager.edited_variant = variant;
					parameters.field_c = 0;
					screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index,
						3, 4, (long)actions_screen_load_game_variant);
					parameters.load(&parameters);
				}
				else if (opens_map_selection)
				{
					parameters.field_c = 0;
					screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index,
						5, 4, (long)custom_game_maps_screen_load_coop);
					parameters.load(&parameters);
				}
				else
				{
					session_lobby_set_variant(&variant);
					get_screen()->start_animation(3);
				}
				return;
			}
			refreshes_after_deletion = true;
			g_saved_variant_delete_index = entry->variant;
		}
		else g_saved_variant_delete_index = selected;
		dialog_choice_show(1, 0x79, 4, 1 << (*controller)->controller_index, variant_list_on_delete_confirmed, 0, 0);
		return;
	}
	g_saved_game_storage_globals.last_error = 0;
	if (saved_game_find_free_name(game_type, name))
	{
		long saved = game_variant_create_saved_file(game_type, (*controller)->controller_index, name);
		if (saved != NONE)
		{
			s_game_variant variant;
			selected = entry->variant;
			if (selected == NONE)
			{
				if (game_variant_load(saved, &variant))
				{
					g_window_manager.edited_variant_file_index = saved;
					g_window_manager.edited_variant = variant;
					ui_game_variant_build_default(&g_window_manager.edited_variant, game_type);
					long maximum_count = 0x20;
					unicode_string_copy(g_window_manager.edited_variant.name, variant.name, maximum_count);
					virtual_keyboard_open_for_variant((*controller)->controller_index, 5,
						saved_game_file_type_from_variant(&g_window_manager.edited_variant), g_window_manager.edited_variant.name, maximum_count);
					return;
				}
			}
			else if (game_variant_load(selected, &variant))
			{
				g_window_manager.edited_variant_file_index = saved;
				g_window_manager.edited_variant = variant;
				g_window_manager.edited_variant.flags &= ~1;
				virtual_keyboard_open_for_variant((*controller)->controller_index, 7,
					saved_game_file_type_from_variant(&g_window_manager.edited_variant), g_window_manager.edited_variant.name, 0x20);
				return;
			}
		}
	}
	dialog_show_variant_storage_error(g_saved_game_storage_globals.last_error, user_flags);
}

/* The screen with the list and the name and description of the focused variant. game_type is a type of
   e_saved_game_type: 1 slayer, 2 king of the hill, 4 oddball, 5 juggernaut, 7 capture the flag, 8 assault,
   9 territories. With both flags off the choice goes to the lobby. */
class c_custom_game_profile_screen : public c_screen_with_menu
{
public:
	c_custom_game_profile_screen(long screen_id, long a, long b, word user_flags);

	virtual void v3();
	virtual void v17();
	__declspec(noinline) void update_variant_info();
	virtual screen_load_proc get_load_proc();

	c_saved_variant_menu list;
	long game_type;
	bool is_edit_mode;
	bool opens_map_selection;
};

c_ui_screen *__stdcall variant_slayer_screen_load_edit(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_slayer_screen_load_squad(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_slayer_screen_load_maps(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_hill_screen_load_edit(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_hill_screen_load_squad(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_hill_screen_load_maps(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_oddball_screen_load_edit(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_oddball_screen_load_squad(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_oddball_screen_load_maps(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_juggernaut_screen_load_edit(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_juggernaut_screen_load_squad(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_juggernaut_screen_load_maps(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_ctf_screen_load_edit(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_ctf_screen_load_squad(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_ctf_screen_load_maps(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_assault_screen_load_edit(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_assault_screen_load_squad(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_assault_screen_load_maps(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_territories_screen_load_edit(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_territories_screen_load_squad(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_territories_screen_load_maps(s_screen_parameters *parameters);

// @retail 0x2c9ddb
c_custom_game_profile_screen::c_custom_game_profile_screen(long screen_id, long a, long b, word user_flags) :
	c_screen_with_menu(screen_id, a, b, user_flags, &list),
	list(user_flags),
	game_type(1),
	is_edit_mode(false),
	opens_map_selection(false)
{
}

// Hands the game type and the mode on to the list.
// @retail 0x2c9e26
void c_custom_game_profile_screen::v17()
{
	list.game_type = game_type;
	list.is_edit_mode = is_edit_mode;
	list.opens_map_selection = opens_map_selection;
}

// The destructors of the two classes are not written out: they only destroy the members and the base class.
// @retail 0x2c9e4b deleting c_custom_game_profile_screen
// @retail 0x2c9e9f destructor c_custom_game_profile_screen
// @retail 0x2c9f55 deleting c_saved_variant_menu
// @retail 0x2c9e69 destructor c_saved_variant_menu

// The list's data has room for 0x1065 variants and the item that makes a new one.
// @retail 0x2c9eb4
c_saved_variant_menu::c_saved_variant_menu(word user_flags) :
	c_ui_item_list(user_flags),
	game_type(1),
	value49a0(NONE),
	previous_edit_file_index(NONE),
	is_edit_mode(false),
	opens_map_selection(false),
	refreshes_after_deletion(false),
	handler(this, (list_item_method)&c_saved_variant_menu::handle_item)
{
	data = user_interface_data_new("custom game profile list", 0x1066, sizeof(s_variant_item));
	record_pool_activate(data);
	delegate_register(&item_handlers, &handler);
}

// Fills the list and saves the variant that was being edited, if there is one. When the choice is for the
// lobby, the variant chosen last gets the focus.
// @retail 0x2c9f73
void c_saved_variant_menu::v1()
{
	fill_and_select_first();
	game_variant_commit_changes();
	((c_widget *)this)->c_widget::v9();
	if (!is_edit_mode && !opens_map_selection)
	{
		select_last_variant();
	}
}

// Gives the focus to the variant that was chosen last, if it is in the list.
// @retail 0x2c9fa2
void c_saved_variant_menu::select_last_variant()
{
	byte buffer[0x130];
	long variant = global_preferences_get_game_variant(buffer);

	if (variant != NONE)
	{
		s_list_item_iterator iterator;

		iterator.iterator.index = NONE;
		iterator.iterator.datum_index = NONE;
		iterator.iterator.data = data;
		while (list_item_iterator_next(&iterator))
		{
			if (((s_variant_item *)iterator.item)->variant == variant)
			{
				select_datum(iterator.iterator.datum_index);
				break;
			}
		}
	}
}

/* Shows the variant's name in the list item, or a fixed text for the item that makes a new variant. The
   icon is hidden for both. */
// @retail 0x2c9ff4
void c_saved_variant_menu::v20(c_ui_widget *item, long unused)
{
	long datum = ((c_ui_list_entry *)item)->datum_index;
	c_label_widget_base *text = (c_label_widget_base *)item->find_child(6, 0, false);
	c_ui_widget *icon = item->find_child(8, 2, false);

	if (datum != NONE)
	{
		s_variant_item *entry = &((s_variant_item *)data->data)[datum & 0xffff];

		if (entry->variant == NONE)
		{
			if (text)
			{
				text->widget_text_set_from_screen(0x120001db);
			}
			if (icon)
			{
				icon->is_visible = false;
			}
		}
		else
		{
			if (text)
			{
				word name[0x80];

				saved_game_copy_file_title(entry->variant, name);
				text->widget_get_text_buffer()->set_text(name);
			}
			if (icon)
			{
				icon->is_visible = false;
			}
		}
	}
}

// Fills the list again when the editing of a variant has ended, or when an unreadable one has been deleted.
// @retail 0x2ca091
void c_saved_variant_menu::v3()
{
	if (previous_edit_file_index != NONE && g_window_manager.edited_variant_file_index == NONE || refreshes_after_deletion && g_saved_variant_delete_index == NONE)
	{
		fill_and_keep_focus();
		refreshes_after_deletion = false;
	}
	previous_edit_file_index = g_window_manager.edited_variant_file_index;
	((c_widget *)this)->c_widget::v11();
}

// @retail 0x2ca225
void c_saved_variant_menu::fill_and_select_first()
{
	fill();
	select_datum(record_pool_next_used(data, NONE));
}

// Fills the list and puts the focus back at the same place, or on the last item if the list became shorter.
// @retail 0x2ca244
void c_saved_variant_menu::fill_and_keep_focus()
{
	long index = get_focused_datum() & 0xffff;

	fill();
	if (index < 0)
	{
		index = 0;
	}
	else if (index > data->actual_count - 1)
	{
		index = data->actual_count - 1;
	}
	select_datum(index_to_datum_index(data, index));
}

// Returns the function that creates this screen for its game type and mode. Race (3) and headhunter (6)
// have no screens of their own and get those of oddball and capture the flag.
// @retail 0x2cac1a
screen_load_proc c_custom_game_profile_screen::get_load_proc()
{
    if (game_type != 1) {
        if (game_type != 2) {
            if (game_type > 4) {
                if (game_type != 5) {
                    if (game_type > 7) {
                        if (game_type != 8) {
                            if (is_edit_mode) return variant_territories_screen_load_edit;
                            if (opens_map_selection) return variant_territories_screen_load_maps;
                            return variant_territories_screen_load_squad;
                        } else {
                            if (is_edit_mode) return variant_assault_screen_load_edit;
                            if (opens_map_selection) return variant_assault_screen_load_maps;
                            return variant_assault_screen_load_squad;
                        }
                    } else {
                        if (is_edit_mode) return variant_ctf_screen_load_edit;
                        if (opens_map_selection) return variant_ctf_screen_load_maps;
                        return variant_ctf_screen_load_squad;
                    }
                } else {
                    if (is_edit_mode) return variant_juggernaut_screen_load_edit;
                    if (opens_map_selection) return variant_juggernaut_screen_load_maps;
                    return variant_juggernaut_screen_load_squad;
                }
            } else {
                if (is_edit_mode) return variant_oddball_screen_load_edit;
                if (opens_map_selection) return variant_oddball_screen_load_maps;
                return variant_oddball_screen_load_squad;
            }
        } else {
            if (is_edit_mode) return variant_hill_screen_load_edit;
            if (opens_map_selection) return variant_hill_screen_load_maps;
            return variant_hill_screen_load_squad;
        }
    } else {
        if (is_edit_mode) return variant_slayer_screen_load_edit;
        if (opens_map_selection) return variant_slayer_screen_load_maps;
        return variant_slayer_screen_load_squad;
    }
}

/* The functions that create the screen, three for each game type: to edit variants, to choose one for the
   lobby, and to choose one and go on to the maps. The one for the lobby uses another screen definition
   (0xd0). */

// Creates the screen for editing or creating Slayer variants.
// @retail 0x2ca4cd
c_ui_screen *__stdcall variant_slayer_screen_load_edit(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = 1;
	screen->is_edit_mode = true;
	screen->opens_map_selection = false;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the screen for choosing a Slayer variant for the lobby.
// @retail 0x2ca525
c_ui_screen *__stdcall variant_slayer_screen_load_squad(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xd0, parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = 1;
	screen->is_edit_mode = false;
	screen->opens_map_selection = false;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the Slayer variant list that opens map selection after a choice.
// @retail 0x2ca580
c_ui_screen *__stdcall variant_slayer_screen_load_maps(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = 1;
	screen->is_edit_mode = false;
	screen->opens_map_selection = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the screen for editing or creating King of the Hill variants.
// @retail 0x2ca5d8
c_ui_screen *__stdcall variant_hill_screen_load_edit(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = 2;
	screen->is_edit_mode = true;
	screen->opens_map_selection = false;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the screen for choosing a King of the Hill variant for the lobby.
// @retail 0x2ca630
c_ui_screen *__stdcall variant_hill_screen_load_squad(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xd0, parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = 2;
	screen->is_edit_mode = false;
	screen->opens_map_selection = false;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the King of the Hill variant list that opens map selection after a choice.
// @retail 0x2ca68b
c_ui_screen *__stdcall variant_hill_screen_load_maps(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = 2;
	screen->is_edit_mode = false;
	screen->opens_map_selection = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the screen for editing or creating Oddball variants.
// @retail 0x2ca6e3
c_ui_screen *__stdcall variant_oddball_screen_load_edit(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = 4;
	screen->is_edit_mode = true;
	screen->opens_map_selection = false;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the screen for choosing an Oddball variant for the lobby.
// @retail 0x2ca73b
c_ui_screen *__stdcall variant_oddball_screen_load_squad(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xd0, parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = 4;
	screen->is_edit_mode = false;
	screen->opens_map_selection = false;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the Oddball variant list that opens map selection after a choice.
// @retail 0x2ca796
c_ui_screen *__stdcall variant_oddball_screen_load_maps(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = 4;
	screen->is_edit_mode = false;
	screen->opens_map_selection = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the screen for editing or creating Juggernaut variants.
// @retail 0x2ca7ee
c_ui_screen *__stdcall variant_juggernaut_screen_load_edit(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = 5;
	screen->is_edit_mode = true;
	screen->opens_map_selection = false;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the screen for choosing a Juggernaut variant for the lobby.
// @retail 0x2ca846
c_ui_screen *__stdcall variant_juggernaut_screen_load_squad(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xd0, parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = 5;
	screen->is_edit_mode = false;
	screen->opens_map_selection = false;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the Juggernaut variant list that opens map selection after a choice.
// @retail 0x2ca8a1
c_ui_screen *__stdcall variant_juggernaut_screen_load_maps(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = 5;
	screen->is_edit_mode = false;
	screen->opens_map_selection = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the screen for editing or creating Capture the Flag variants.
// @retail 0x2ca8f9
c_ui_screen *__stdcall variant_ctf_screen_load_edit(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = 7;
	screen->is_edit_mode = true;
	screen->opens_map_selection = false;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the screen for choosing a Capture the Flag variant for the lobby.
// @retail 0x2ca951
c_ui_screen *__stdcall variant_ctf_screen_load_squad(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xd0, parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = 7;
	screen->is_edit_mode = false;
	screen->opens_map_selection = false;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the Capture the Flag variant list that opens map selection after a choice.
// @retail 0x2ca9ac
c_ui_screen *__stdcall variant_ctf_screen_load_maps(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = 7;
	screen->is_edit_mode = false;
	screen->opens_map_selection = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the screen for editing or creating Assault variants.
// @retail 0x2caa04
c_ui_screen *__stdcall variant_assault_screen_load_edit(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = 8;
	screen->is_edit_mode = true;
	screen->opens_map_selection = false;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the screen for choosing an Assault variant for the lobby.
// @retail 0x2caa5c
c_ui_screen *__stdcall variant_assault_screen_load_squad(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xd0, parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = 8;
	screen->is_edit_mode = false;
	screen->opens_map_selection = false;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the Assault variant list that opens map selection after a choice.
// @retail 0x2caab7
c_ui_screen *__stdcall variant_assault_screen_load_maps(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = 8;
	screen->is_edit_mode = false;
	screen->opens_map_selection = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the screen for editing or creating Territories variants.
// @retail 0x2cab0f
c_ui_screen *__stdcall variant_territories_screen_load_edit(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = 9;
	screen->is_edit_mode = true;
	screen->opens_map_selection = false;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the screen for choosing a Territories variant for the lobby.
// @retail 0x2cab67
c_ui_screen *__stdcall variant_territories_screen_load_squad(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xd0, parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = 9;
	screen->is_edit_mode = false;
	screen->opens_map_selection = false;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the Territories variant list that opens map selection after a choice.
// @retail 0x2cabc2
c_ui_screen *__stdcall variant_territories_screen_load_maps(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = 9;
	screen->is_edit_mode = false;
	screen->opens_map_selection = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

#include <string.h>
#include "game_variant_validation.h"
void __stdcall saved_game_list_by_type(long controller, long type, word *capacity, long *indices, bool include_cached);
bool game_variant_load(long file_index, s_game_variant *variant);
long string_get_text_handle(long index);
void list_assign_initial_records(c_widget *widget);

// Builds the items from the variants of the game type, saved and built in. In edit mode the item that makes a
// new variant comes first. A built-in variant that has a preset_text_index from 0 to 100 gets the description
// with that number; the other variants share one text.
// @retail 0x2ca0d9
void c_saved_variant_menu::fill()
{
    long indices[0x1065];
    word count = 0x1065;
    saved_game_list_by_type(get_controller_index(), game_type, &count, indices, true);
    record_pool_release_all(data);
    memset(variants, 0xff, sizeof(variants));
    if (is_edit_mode)
    {
        long index = record_pool_allocate(data);
        s_variant_item *item = &((s_variant_item *)data->data)[index & 0xffff];
        item->variant = NONE;
        item->load_status = 0;
        item->string_handle = 0x1b000289;
    }
    long i = 0;
    long limit = count < 0x1065 ? count : 0x1065;
    for (; i < limit; ++i)
    {
        long index = record_pool_allocate(data);
        s_variant_item *item = &((s_variant_item *)data->data)[index & 0xffff];
        long file_index = indices[i];
        item->load_status = 0;
        item->variant = file_index;
        item->string_handle = 0x0400021c;
        s_game_variant variant;
        if (game_variant_load(indices[i], &variant) && (bool)(((dword)indices[i] >> 21) & 1))
        {
            char value = *((char *)&variant + 3);
            long clamped = value < 0 ? 0 : (value > 100 ? 100 : value);
            if (clamped == value)
                item->string_handle = string_get_text_handle(value);
        }
        variants[i] = index;
    }
    list_assign_initial_records((c_widget *)this);
}

void __stdcall saved_game_delete_and_reindex(long index);

// Deletes the variant that waits for it, after the user has confirmed.
// @retail 0x2cb001
bool __stdcall variant_list_on_delete_confirmed(long unused)
{
    /* Written this way to match the original's code. */
    long const *unused_reference = &unused;
    (void)unused_reference;
    saved_game_delete_and_reindex(g_saved_variant_delete_index);
    g_saved_variant_delete_index = NONE;
    return true;
}

void widget_text_set_cached_string(c_ui_widget *widget, word *string);
void __stdcall widget_text_set_if_ready(c_ui_widget *widget, long string_handle);
struct s_picture_widget_view;
void bitmap_widget_set_frame(s_picture_widget_view *widget, short frame);

// Shows the name and the description of the focused variant, and the widget that marks a built-in one.
// @retail 0x2caf0f
void c_custom_game_profile_screen::update_variant_info()
{
    long selected = list.get_focused_datum();
    s_record_pool *data = list.data;
    if (selected != NONE && data)
    {
        s_variant_item *entry = &((s_variant_item *)data->data)[selected & 0xffff];
        if (entry)
        {
            c_ui_widget *saved = find_child(6, 6, false);
            c_ui_widget *bitmap = find_child(8, 2, false);
            c_ui_widget *name = find_child(6, 3, false);
            c_ui_widget *description = find_child(6, 4, false);
            bool is_saved = false;
            if (entry->variant != NONE && (bool)(((dword)entry->variant >> 21) & 1))
                is_saved = true;
            if (saved) saved->is_visible = is_saved;
            if (bitmap) bitmap->is_visible = false;
            if (name)
            {
                if (entry->variant == NONE)
                    widget_text_set_if_ready(name, 0x120001db);
                else
                {
                    word text[128];
                    saved_game_copy_file_title(entry->variant, text);
                    widget_text_set_cached_string(name, text);
                }
            }
            if (description) widget_text_set_if_ready(description, entry->string_handle);
        }
    }
}

// Updates the screen: the title, the help text and the picture of the game type, and the focused variant.
// Race (3) and headhunter (6) show those of juggernaut.
// @retail 0x2cad45
void c_custom_game_profile_screen::v3()
{
    c_label_widget_base *title = (c_label_widget_base *)find_child(6, 2, false);
    c_label_widget_base *help = (c_label_widget_base *)find_child(6, 5, false);
    c_ui_widget *bitmap = find_child(8, 4, false);
    if (title) title->is_visible = true;
    if (help) help->is_visible = true;
    if (bitmap) bitmap->is_visible = true;
    switch (game_type)
    {
    case 8:
        if (title) title->widget_text_set_from_screen(0x180001ce);
        if (help) help->widget_text_set_from_screen(0x110001d8);
        if (bitmap) bitmap_widget_set_frame((s_picture_widget_view *)bitmap, 7);
        break;
    case 7:
        if (title) title->widget_text_set_from_screen(0x210001cd);
        if (help) help->widget_text_set_from_screen(0x1a0001d7);
        if (bitmap) bitmap_widget_set_frame((s_picture_widget_view *)bitmap, 6);
        break;
    case 1:
        if (title) title->widget_text_set_from_screen(0x170001c7);
        if (help) help->widget_text_set_from_screen(0x100001d1);
        if (bitmap) bitmap_widget_set_frame((s_picture_widget_view *)bitmap, 0);
        break;
    case 4:
        if (title) title->widget_text_set_from_screen(0x180001ca);
        if (help) help->widget_text_set_from_screen(0x110001d4);
        if (bitmap) bitmap_widget_set_frame((s_picture_widget_view *)bitmap, 3);
        break;
    case 2:
        if (title) title->widget_text_set_from_screen(0x210001c8);
        if (help) help->widget_text_set_from_screen(0x1a0001d2);
        if (bitmap) bitmap_widget_set_frame((s_picture_widget_view *)bitmap, 1);
        break;
    case 3:
    case 5:
    case 6:
        if (title) title->widget_text_set_from_screen(0x1b0001cb);
        if (help) help->widget_text_set_from_screen(0x140001d5);
        if (bitmap) bitmap_widget_set_frame((s_picture_widget_view *)bitmap, 4);
        break;
    case 9:
        if (title) title->widget_text_set_from_screen(0x1c0001cf);
        if (help) help->widget_text_set_from_screen(0x150001d9);
        if (bitmap) bitmap_widget_set_frame((s_picture_widget_view *)bitmap, 8);
        break;
    }
    update_variant_info();
    c_ui_widget::v3();
}
