// @flags /O1 /Oi /Gr
/* The variant screen lists saved and built-in sets of rules for a game type. The screen has three
   modes: to edit variants, to choose one for the lobby, and to choose one and go on to the maps.
   Start at c_saved_variant_menu::handle_item for what happens when the player chooses a variant.
   c_custom_game_profile_screen is the screen around the list. The functions named variant_..._screen_load_... create it,
   one for each game type and mode. */

#include "saved_game_variant_types.h"
#include "base_definitions.h"
#include "screen_widgets.h"
#include "settings_and_options_screens.h"
#include "window_channels.h"
#include "user_interface_lists.h"
#include "ui_widget_base.h"
#include "saved_game_storage.h"

#include "variant_selection_screens.h"
#include "window_manager.h"
#include "saved_game_catalog.h"
#include "saved_game_file_names.h"
#include "game_variant_creation.h"
#include "game_variant_presets.h"
#include "ui_definition.h"
#include "saved_game_storage_blocks.h"
#include "screen_text_entry.h"
#include "session_lobby.h"
#include "record_pool.h"
#include "string_id_numbers.h"
#include "list_widget_navigation.h"
#include "widget_buttons_and_text.h"
#include "ui_widgets.h"
#include "dialog_screens.h"
#include "unicode_characters.h"
#include "settings_menu_rows.h"
#include "game_variant_validation.h"
#include "screen_ids.h"
#include <string.h>

/* Reads the last choice or a default variant and returns the file index or NONE. */
long __stdcall global_preferences_get_game_variant(s_game_variant *variant);

/* The confirmation dialog uses this file index to delete an unreadable variant. */
long g_saved_variant_delete_index;

/* The list holds every saved and every built-in variant there can be. */
CHECK_LAYOUT(k_listed_variant_limit == (long)k_saved_game_location_count + (long)k_saved_game_builtin_file_count);

/* The texts of the screen, as string handles (string_handles.h). The numbers left out in the two groups are those of
   race and headhunter, which this screen does not show. The names are in capital letters. */
enum
{
	_text_new_variant = 0x120001db,
	_text_new_variant_description = 0x1b000289,

	_text_game_type_description_slayer = 0x170001c7,
	_text_game_type_description_king_of_the_hill = 0x210001c8,
	_text_game_type_description_oddball = 0x180001ca,
	_text_game_type_description_juggernaut = 0x1b0001cb,
	_text_game_type_description_capture_the_flag = 0x210001cd,
	_text_game_type_description_assault = 0x180001ce,
	_text_game_type_description_territories = 0x1c0001cf,

	_text_game_type_name_slayer = 0x100001d1,
	_text_game_type_name_king_of_the_hill = 0x1a0001d2,
	_text_game_type_name_oddball = 0x110001d4,
	_text_game_type_name_juggernaut = 0x140001d5,
	_text_game_type_name_capture_the_flag = 0x1a0001d7,
	_text_game_type_name_assault = 0x110001d8,
	_text_game_type_name_territories = 0x150001d9
};

/* Child indices in the variant screen layout. Labels and images have separate numbering. */
enum
{
	k_variant_game_type_description_label = 2,
	k_variant_name_label = 3,
	k_variant_description_label = 4,
	k_variant_game_type_name_label = 5,
	k_variant_builtin_label = 6,
	k_variant_hidden_image = 2,
	k_variant_game_type_image = 4,
	// Each list row has its own children.
	k_variant_row_icon = 2
};

/* One row of the list. file_index names the variant's file and is NONE for the new variant row. string_handle selects
   the description in the screen's string list. A load_status of NONE marks a variant known to be unreadable.
   Unless it is copying a built-in variant, handle_item offers to delete that file without loading it.
   fill never stores NONE in load_status. It sets it to 0 even when it fails to load the variant, so selecting
   an existing file tries to load it again. */
struct s_variant_item
{
	short salt;
	short load_status;
	long file_index;
	long string_handle;
};

bool __stdcall variant_list_on_delete_confirmed(long controller_index);
c_ui_screen *__stdcall actions_screen_load_game_variant(s_screen_parameters *parameters);
c_ui_screen *__stdcall custom_game_maps_screen_load_after_variant(s_screen_parameters *parameters);

/* Acts on the row that the player chose. In edit mode, a saved variant opens the actions screen, which offers
   Edit, Rename and Delete. The new item and built-in variants instead create a file and ask for a name,
   starting from the game type defaults or a copy of the built-in variant.
   Outside edit mode, the choice opens map selection if opens_map_selection is set. Otherwise it tries to set
   the lobby variant and closes the screen.
   An unreadable selection prompts for deletion except when copying a built-in variant. */
// @retail 0x2ca284
void c_saved_variant_menu::handle_item(s_widget_event_header **controller, long *item)
{
	if (*item == NONE)
	{
		return;
	}

	s_variant_item *entry = &((s_variant_item *)data->data)[*item & k_record_pool_index_mask];
	byte name[k_saved_game_full_name_capacity * (long)sizeof(word)];
	long selected_file_index = entry->file_index;

	/* a saved variant, or any variant outside edit mode */
	if (selected_file_index != NONE && !(is_edit_mode && SAVED_GAME_INDEX_IS_BUILTIN(entry->file_index)))
	{
		if (entry->load_status != NONE)
		{
			s_game_variant variant;
			if (game_variant_load(selected_file_index, &variant))
			{
				s_screen_parameters parameters;
				if (is_edit_mode)
				{
					g_window_manager.edited_variant_file_index = entry->file_index;
					g_window_manager.edited_variant = variant;
					parameters.unused0c = 0;
					screen_parameters_initialize(&parameters, 0, 0,
						1 << (*controller)->controller_index,
						_window_channel_submenu, k_window_channel_shared_window, (long)actions_screen_load_game_variant);
					parameters.load(&parameters);
				}
				else if (opens_map_selection)
				{
					/* Loading only checks the file here. The lobby keeps its current variant. */
					parameters.unused0c = 0;
					screen_parameters_initialize(&parameters, 0, 0,
						1 << (*controller)->controller_index,
						_window_channel_menu, k_window_channel_shared_window,
							(long)custom_game_maps_screen_load_after_variant);
					parameters.load(&parameters);
				}
				else
				{
					session_lobby_set_variant(&variant);
					get_screen()->start_animation(_widget_animation_close);
				}
				return;
			}
			refreshes_after_deletion = true;
			g_saved_variant_delete_index = entry->file_index;
		}
		else
		{
			g_saved_variant_delete_index = selected_file_index;
		}
		dialog_choice_show(_window_channel_dialog, _dialog_unreadable_variant, k_window_channel_shared_window,
			1 << (*controller)->controller_index, variant_list_on_delete_confirmed, 0, 0);
		return;
	}

	/* Reserve a file under a free name. The new variant row keeps that name when applying
	   the menu defaults. A copy starts with the built-in variant's settings and name. */
	g_saved_game_storage_globals.last_error = _saved_game_error_none;
	if (saved_game_find_free_name(game_type, name))
	{
		long new_file_index = game_variant_create_saved_file(game_type, (*controller)->controller_index, name);
		if (new_file_index != NONE)
		{
			s_game_variant variant;
			selected_file_index = entry->file_index;
			if (selected_file_index == NONE)
			{
				if (game_variant_load(new_file_index, &variant))
				{
					g_window_manager.edited_variant_file_index = new_file_index;
					g_window_manager.edited_variant = variant;
					ui_game_variant_build_default(&g_window_manager.edited_variant, game_type);
					long maximum_count = k_variant_name_capacity;
					unicode_string_copy(g_window_manager.edited_variant.name, variant.name, maximum_count);
					virtual_keyboard_open_for_variant((*controller)->controller_index,
						_virtual_keyboard_new_variant_name,
						saved_game_file_type_from_variant(&g_window_manager.edited_variant),
							g_window_manager.edited_variant.name, maximum_count);
					return;
				}
			}
			else if (game_variant_load(selected_file_index, &variant))
			{
				g_window_manager.edited_variant_file_index = new_file_index;
				g_window_manager.edited_variant = variant;
				g_window_manager.edited_variant.flags &= ~k_variant_header_flag_mask;
				virtual_keyboard_open_for_variant((*controller)->controller_index,
					_virtual_keyboard_copied_variant_name,
					saved_game_file_type_from_variant(&g_window_manager.edited_variant),
						g_window_manager.edited_variant.name, k_variant_name_capacity);
				return;
			}
		}
	}
	dialog_show_variant_storage_error(g_saved_game_storage_globals.last_error, user_flags);
}

/* The screen with the list and the name and description of the focused variant. Profile in the class name means
   a variant, as in the label of the list's pool, "custom game profile list". It is not a player profile.
   game_type is an e_saved_game_type. With both flags off the choice goes to the lobby. */
class c_custom_game_profile_screen : public c_screen_with_menu
{
public:
	c_custom_game_profile_screen(long screen_id, long channel, long window_slot, word user_flags);

	virtual void update_tree();
	virtual void before_load();
	__declspec(noinline) void update_variant_info();
	virtual screen_load_proc get_load_proc();

	c_saved_variant_menu list;
	long game_type;
	bool is_edit_mode;
	bool opens_map_selection;
};

// Creates the screen with its list. Each loader below then sets the game type and the mode.
// @retail 0x2c9ddb
c_custom_game_profile_screen::c_custom_game_profile_screen(long screen_id, long channel, long window_slot,
	word user_flags) :
	c_screen_with_menu(screen_id, channel, window_slot, user_flags, &list),
	list(user_flags),
	game_type(_saved_game_type_slayer),
	is_edit_mode(false),
	opens_map_selection(false)
{
}

// Hands the game type and the mode on to the list.
// @retail 0x2c9e26
void c_custom_game_profile_screen::before_load()
{
	list.game_type = game_type;
	list.is_edit_mode = is_edit_mode;
	list.opens_map_selection = opens_map_selection;
}

// @retail 0x2c9e4b deleting c_custom_game_profile_screen
// @retail 0x2c9e9f destructor c_custom_game_profile_screen
// @retail 0x2c9f55 deleting c_saved_variant_menu
// @retail 0x2c9e69 destructor c_saved_variant_menu

// Sets up the variant list and registers the handler for the player's choice.
// The list has room for all variants and the item that makes a new one.
// @retail 0x2c9eb4
c_saved_variant_menu::c_saved_variant_menu(word user_flags) :
	c_ui_item_list(user_flags),
	game_type(_saved_game_type_slayer),
	unused49a0(NONE),
	previous_edit_file_index(NONE),
	is_edit_mode(false),
	opens_map_selection(false),
	refreshes_after_deletion(false),
	handler(this, (list_item_method)&c_saved_variant_menu::handle_item)
{
	data = user_interface_data_new("custom game profile list", k_listed_variant_limit + 1, sizeof(s_variant_item));
	record_pool_activate(data);
	delegate_register(&item_handlers, &handler);
}

// Fills the list and commits pending edits to a user variant. When the choice is for the
// lobby, the variant chosen last gets the focus.
// @retail 0x2c9f73
void c_saved_variant_menu::initialize()
{
	fill_and_select_first();
	game_variant_commit_changes();
	// The base calls go through c_widget, a second view of the same list (ui_widget_base.h).
	((c_widget *)this)->c_widget::initialize();
	if (!is_edit_mode && !opens_map_selection)
	{
		select_last_variant();
	}
}

// Gives the focus to the variant that was chosen last, if it is in the list.
// @retail 0x2c9fa2
void c_saved_variant_menu::select_last_variant()
{
	s_game_variant variant;
	long last_file_index = global_preferences_get_game_variant(&variant);

	if (last_file_index != NONE)
	{
		s_list_item_iterator iterator;

		iterator.iterator.index = NONE;
		iterator.iterator.datum_index = NONE;
		iterator.iterator.data = data;
		while (list_item_iterator_next(&iterator))
		{
			if (((s_variant_item *)iterator.item)->file_index == last_file_index)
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
void c_saved_variant_menu::bind_item_row(c_ui_widget *item, long unused)
{
	long datum = ((c_ui_list_entry *)item)->datum_index;
	c_label_widget_base *text = (c_label_widget_base *)item->find_child(_ui_widget_label, 0, false);
	c_ui_widget *icon = item->find_child(_ui_widget_image, k_variant_row_icon, false);

	if (datum != NONE)
	{
		s_variant_item *entry = &((s_variant_item *)data->data)[datum & k_record_pool_index_mask];

		if (entry->file_index == NONE)
		{
			if (text)
			{
				text->widget_text_set_from_screen(_text_new_variant);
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
				word name[k_saved_game_title_capacity];

				saved_game_copy_file_title(entry->file_index, name);
				text->widget_get_text()->set_text(name);
			}
			if (icon)
			{
				icon->is_visible = false;
			}
		}
	}
}

// Fills the list again when the editing of a variant has ended, or when the player confirms deletion of an unreadable one.
// @retail 0x2ca091
void c_saved_variant_menu::update_tree()
{
	if (previous_edit_file_index != NONE && g_window_manager.edited_variant_file_index == NONE ||
		refreshes_after_deletion && g_saved_variant_delete_index == NONE)
	{
		fill_and_keep_focus();
		refreshes_after_deletion = false;
	}
	previous_edit_file_index = g_window_manager.edited_variant_file_index;
	((c_widget *)this)->c_widget::update_tree();
}

// Fills the list and gives the focus to its first row.
// @retail 0x2ca225
void c_saved_variant_menu::fill_and_select_first()
{
	fill();
	select_datum(record_pool_next_used(data, NONE));
}

// Fills the list again and keeps the focus on the same row number, or on the last row if the list shrank.
// A missing focus (NONE) becomes 0xffff after masking, so it too selects the last row if the rebuilt list has any rows.
// @retail 0x2ca244
void c_saved_variant_menu::fill_and_keep_focus()
{
	long index = get_focused_datum() & k_record_pool_index_mask;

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

// Returns the function that creates this screen for its game type and mode. Race and headhunter
// have no screens of their own and get those of oddball and capture the flag.
// @retail 0x2cac1a
screen_load_proc c_custom_game_profile_screen::get_load_proc()
{
	// Editing takes precedence over opening the map list.
	if (game_type != _saved_game_type_slayer)
	{
		if (game_type != _saved_game_type_king_of_the_hill)
		{
			if (game_type > _saved_game_type_oddball)
			{
				if (game_type != _saved_game_type_juggernaut)
				{
					if (game_type > _saved_game_type_capture_the_flag)
					{
						if (game_type != _saved_game_type_assault)
						{
							if (is_edit_mode)
							{
								return variant_territories_screen_load_edit;
							}
							if (opens_map_selection)
							{
								return variant_territories_screen_load_maps;
							}
							return variant_territories_screen_load_squad;
						}
						else
						{
							if (is_edit_mode)
							{
								return variant_assault_screen_load_edit;
							}
							if (opens_map_selection)
							{
								return variant_assault_screen_load_maps;
							}
							return variant_assault_screen_load_squad;
						}
					}
					else
					{
						// Headhunter shares the Capture the Flag menu.
						if (is_edit_mode)
						{
							return variant_ctf_screen_load_edit;
						}
						if (opens_map_selection)
						{
							return variant_ctf_screen_load_maps;
						}
						return variant_ctf_screen_load_squad;
					}
				}
				else
				{
					if (is_edit_mode)
					{
						return variant_juggernaut_screen_load_edit;
					}
					if (opens_map_selection)
					{
						return variant_juggernaut_screen_load_maps;
					}
					return variant_juggernaut_screen_load_squad;
				}
			}
			else
			{
				// Race shares the Oddball menu.
				if (is_edit_mode)
				{
					return variant_oddball_screen_load_edit;
				}
				if (opens_map_selection)
				{
					return variant_oddball_screen_load_maps;
				}
				return variant_oddball_screen_load_squad;
			}
		}
		else
		{
			if (is_edit_mode)
			{
				return variant_hill_screen_load_edit;
			}
			if (opens_map_selection)
			{
				return variant_hill_screen_load_maps;
			}
			return variant_hill_screen_load_squad;
		}
	}
	else
	{
		if (is_edit_mode)
		{
			return variant_slayer_screen_load_edit;
		}
		if (opens_map_selection)
		{
			return variant_slayer_screen_load_maps;
		}
		return variant_slayer_screen_load_squad;
	}
}

/* The functions that create the screen, three for each game type: to edit variants, to choose one for the lobby, and to
   choose one and go on to the maps. The choice for the lobby has a screen definition of its own. */

// Creates the screen for editing or creating Slayer variants.
// @retail 0x2ca4cd
c_ui_screen *__stdcall variant_slayer_screen_load_edit(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(_screen_variants, parameters->channel,
		parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = _saved_game_type_slayer;
	screen->is_edit_mode = true;
	screen->opens_map_selection = false;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the screen for choosing a Slayer variant for the lobby.
// @retail 0x2ca525
c_ui_screen *__stdcall variant_slayer_screen_load_squad(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(_screen_variants_for_squad,
		parameters->channel, parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = _saved_game_type_slayer;
	screen->is_edit_mode = false;
	screen->opens_map_selection = false;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the Slayer variant list that opens map selection after a choice.
// @retail 0x2ca580
c_ui_screen *__stdcall variant_slayer_screen_load_maps(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(_screen_variants, parameters->channel,
		parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = _saved_game_type_slayer;
	screen->is_edit_mode = false;
	screen->opens_map_selection = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the screen for editing or creating King of the Hill variants.
// @retail 0x2ca5d8
c_ui_screen *__stdcall variant_hill_screen_load_edit(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(_screen_variants, parameters->channel,
		parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = _saved_game_type_king_of_the_hill;
	screen->is_edit_mode = true;
	screen->opens_map_selection = false;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the screen for choosing a King of the Hill variant for the lobby.
// @retail 0x2ca630
c_ui_screen *__stdcall variant_hill_screen_load_squad(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(_screen_variants_for_squad,
		parameters->channel, parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = _saved_game_type_king_of_the_hill;
	screen->is_edit_mode = false;
	screen->opens_map_selection = false;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the King of the Hill variant list that opens map selection after a choice.
// @retail 0x2ca68b
c_ui_screen *__stdcall variant_hill_screen_load_maps(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(_screen_variants, parameters->channel,
		parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = _saved_game_type_king_of_the_hill;
	screen->is_edit_mode = false;
	screen->opens_map_selection = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the screen for editing or creating Oddball variants.
// @retail 0x2ca6e3
c_ui_screen *__stdcall variant_oddball_screen_load_edit(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(_screen_variants, parameters->channel,
		parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = _saved_game_type_oddball;
	screen->is_edit_mode = true;
	screen->opens_map_selection = false;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the screen for choosing an Oddball variant for the lobby.
// @retail 0x2ca73b
c_ui_screen *__stdcall variant_oddball_screen_load_squad(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(_screen_variants_for_squad,
		parameters->channel, parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = _saved_game_type_oddball;
	screen->is_edit_mode = false;
	screen->opens_map_selection = false;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the Oddball variant list that opens map selection after a choice.
// @retail 0x2ca796
c_ui_screen *__stdcall variant_oddball_screen_load_maps(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(_screen_variants, parameters->channel,
		parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = _saved_game_type_oddball;
	screen->is_edit_mode = false;
	screen->opens_map_selection = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the screen for editing or creating Juggernaut variants.
// @retail 0x2ca7ee
c_ui_screen *__stdcall variant_juggernaut_screen_load_edit(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(_screen_variants, parameters->channel,
		parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = _saved_game_type_juggernaut;
	screen->is_edit_mode = true;
	screen->opens_map_selection = false;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the screen for choosing a Juggernaut variant for the lobby.
// @retail 0x2ca846
c_ui_screen *__stdcall variant_juggernaut_screen_load_squad(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(_screen_variants_for_squad,
		parameters->channel, parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = _saved_game_type_juggernaut;
	screen->is_edit_mode = false;
	screen->opens_map_selection = false;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the Juggernaut variant list that opens map selection after a choice.
// @retail 0x2ca8a1
c_ui_screen *__stdcall variant_juggernaut_screen_load_maps(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(_screen_variants, parameters->channel,
		parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = _saved_game_type_juggernaut;
	screen->is_edit_mode = false;
	screen->opens_map_selection = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the screen for editing or creating Capture the Flag variants.
// @retail 0x2ca8f9
c_ui_screen *__stdcall variant_ctf_screen_load_edit(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(_screen_variants, parameters->channel,
		parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = _saved_game_type_capture_the_flag;
	screen->is_edit_mode = true;
	screen->opens_map_selection = false;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the screen for choosing a Capture the Flag variant for the lobby.
// @retail 0x2ca951
c_ui_screen *__stdcall variant_ctf_screen_load_squad(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(_screen_variants_for_squad,
		parameters->channel, parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = _saved_game_type_capture_the_flag;
	screen->is_edit_mode = false;
	screen->opens_map_selection = false;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the Capture the Flag variant list that opens map selection after a choice.
// @retail 0x2ca9ac
c_ui_screen *__stdcall variant_ctf_screen_load_maps(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(_screen_variants, parameters->channel,
		parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = _saved_game_type_capture_the_flag;
	screen->is_edit_mode = false;
	screen->opens_map_selection = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the screen for editing or creating Assault variants.
// @retail 0x2caa04
c_ui_screen *__stdcall variant_assault_screen_load_edit(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(_screen_variants, parameters->channel,
		parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = _saved_game_type_assault;
	screen->is_edit_mode = true;
	screen->opens_map_selection = false;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the screen for choosing an Assault variant for the lobby.
// @retail 0x2caa5c
c_ui_screen *__stdcall variant_assault_screen_load_squad(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(_screen_variants_for_squad,
		parameters->channel, parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = _saved_game_type_assault;
	screen->is_edit_mode = false;
	screen->opens_map_selection = false;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the Assault variant list that opens map selection after a choice.
// @retail 0x2caab7
c_ui_screen *__stdcall variant_assault_screen_load_maps(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(_screen_variants, parameters->channel,
		parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = _saved_game_type_assault;
	screen->is_edit_mode = false;
	screen->opens_map_selection = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the screen for editing or creating Territories variants.
// @retail 0x2cab0f
c_ui_screen *__stdcall variant_territories_screen_load_edit(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(_screen_variants, parameters->channel,
		parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = _saved_game_type_territories;
	screen->is_edit_mode = true;
	screen->opens_map_selection = false;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the screen for choosing a Territories variant for the lobby.
// @retail 0x2cab67
c_ui_screen *__stdcall variant_territories_screen_load_squad(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(_screen_variants_for_squad,
		parameters->channel, parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = _saved_game_type_territories;
	screen->is_edit_mode = false;
	screen->opens_map_selection = false;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the Territories variant list that opens map selection after a choice.
// @retail 0x2cabc2
c_ui_screen *__stdcall variant_territories_screen_load_maps(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(_screen_variants, parameters->channel,
		parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->game_type = _saved_game_type_territories;
	screen->is_edit_mode = false;
	screen->opens_map_selection = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Fills the list with the saved and built-in variants of this game type. Edit mode puts the new variant row
// first. A built-in variant uses its preset_text_index to look up its description in the screen's string list.
// Saved variants, unreadable files and out-of-range preset indices use _text_none.
// @retail 0x2ca0d9
void c_saved_variant_menu::fill()
{
	long indices[k_listed_variant_limit];
	word count = k_listed_variant_limit;

	saved_game_list_by_type(get_controller_index(), game_type, &count, indices, true);
	record_pool_release_all(data);
	memset(variant_datum_indices, 0xff, sizeof(variant_datum_indices)); // NONE in every slot
	if (is_edit_mode)
	{
		long index = record_pool_allocate(data);
		s_variant_item *item = &((s_variant_item *)data->data)[index & k_record_pool_index_mask];
		item->file_index = NONE;
		item->load_status = 0;
		item->string_handle = _text_new_variant_description;
	}

	long i = 0;
	long limit = count < k_listed_variant_limit ? count : k_listed_variant_limit;
	for (; i < limit; ++i)
	{
		long index = record_pool_allocate(data);
		s_variant_item *item = &((s_variant_item *)data->data)[index & k_record_pool_index_mask];
		long file_index = indices[i];
		item->load_status = 0;
		item->file_index = file_index;
		item->string_handle = _text_none;

		s_game_variant variant;
		if (game_variant_load(indices[i], &variant) && SAVED_GAME_INDEX_IS_BUILTIN(indices[i]))
		{
			char preset_text_index = variant.preset_text_index;
			long clamped = preset_text_index < 0 ? 0 :
				(preset_text_index > k_last_preset_text_index ? k_last_preset_text_index : preset_text_index);
			if (clamped == preset_text_index)
			{
				item->string_handle = string_get_number_handle(preset_text_index);
			}
		}
		variant_datum_indices[i] = index;
	}
	list_assign_initial_records((c_widget *)this);
}

// Tries to delete the unreadable variant after confirmation and always returns true to close the dialog.
// Clears the file index so update_tree can fill the list again, even if deletion fails.
// @retail 0x2cb001
bool __stdcall variant_list_on_delete_confirmed(long unused)
{
	/* Taking the address of the unused controller index keeps it on the stack to match the original's code. */
	long const *unused_reference = &unused;
	(void)unused_reference;
	saved_game_delete_and_reindex(g_saved_variant_delete_index);
	g_saved_variant_delete_index = NONE;
	return true;
}


// Shows the name and the description of the focused variant, and the widget that marks a built-in one.
// @retail 0x2caf0f
void c_custom_game_profile_screen::update_variant_info()
{
	long focused_datum = list.get_focused_datum();
	s_record_pool *data = list.data;
	if (focused_datum != NONE && data)
	{
		s_variant_item *entry = &((s_variant_item *)data->data)[focused_datum & k_record_pool_index_mask];
		if (entry)
		{
			c_ui_widget *builtin_widget = find_child(_ui_widget_label, k_variant_builtin_label, false);
			c_ui_widget *bitmap = find_child(_ui_widget_image, k_variant_hidden_image, false);
			c_ui_widget *name = find_child(_ui_widget_label, k_variant_name_label, false);
			c_ui_widget *description = find_child(_ui_widget_label, k_variant_description_label, false);
			bool is_builtin = false;
			if (entry->file_index != NONE && SAVED_GAME_INDEX_IS_BUILTIN(entry->file_index))
			{
				is_builtin = true;
			}
			if (builtin_widget)
			{
				builtin_widget->is_visible = is_builtin;
			}
			if (bitmap)
			{
				bitmap->is_visible = false;
			}
			if (name)
			{
				if (entry->file_index == NONE)
				{
					widget_text_set_if_ready(name, _text_new_variant);
				}
				else
				{
					word text[k_saved_game_title_capacity];
					saved_game_copy_file_title(entry->file_index, text);
					widget_text_set_cached_string(name, text);
				}
			}
			if (description)
			{
				widget_text_set_if_ready(description, entry->string_handle);
			}
		}
	}
}

// Updates the screen: the name, the description and the picture of the game type, and the focused variant.
// Race and headhunter show those of juggernaut.
// @retail 0x2cad45
void c_custom_game_profile_screen::update_tree()
{
	// The game type stays visible as the player browses variants.
	c_label_widget_base *type_description = (c_label_widget_base *)find_child(_ui_widget_label, k_variant_game_type_description_label, false);
	c_label_widget_base *type_name = (c_label_widget_base *)find_child(_ui_widget_label, k_variant_game_type_name_label, false);
	c_ui_widget *bitmap = find_child(_ui_widget_image, k_variant_game_type_image, false);
	if (type_description)
	{
		type_description->is_visible = true;
	}
	if (type_name)
	{
		type_name->is_visible = true;
	}
	if (bitmap)
	{
		bitmap->is_visible = true;
	}

	// the game type
	switch (game_type)
	{
	case _saved_game_type_assault:
		if (type_description)
		{
			type_description->widget_text_set_from_screen(_text_game_type_description_assault);
		}
		if (type_name)
		{
			type_name->widget_text_set_from_screen(_text_game_type_name_assault);
		}
		if (bitmap)
		{
			bitmap_widget_set_frame((c_ui_image *)bitmap, _game_type_row_assault);
		}
		break;
	case _saved_game_type_capture_the_flag:
		if (type_description)
		{
			type_description->widget_text_set_from_screen(_text_game_type_description_capture_the_flag);
		}
		if (type_name)
		{
			type_name->widget_text_set_from_screen(_text_game_type_name_capture_the_flag);
		}
		if (bitmap)
		{
			bitmap_widget_set_frame((c_ui_image *)bitmap, _game_type_row_capture_the_flag);
		}
		break;
	case _saved_game_type_slayer:
		if (type_description)
		{
			type_description->widget_text_set_from_screen(_text_game_type_description_slayer);
		}
		if (type_name)
		{
			type_name->widget_text_set_from_screen(_text_game_type_name_slayer);
		}
		if (bitmap)
		{
			bitmap_widget_set_frame((c_ui_image *)bitmap, _game_type_row_slayer);
		}
		break;
	case _saved_game_type_oddball:
		if (type_description)
		{
			type_description->widget_text_set_from_screen(_text_game_type_description_oddball);
		}
		if (type_name)
		{
			type_name->widget_text_set_from_screen(_text_game_type_name_oddball);
		}
		if (bitmap)
		{
			bitmap_widget_set_frame((c_ui_image *)bitmap, _game_type_row_oddball);
		}
		break;
	case _saved_game_type_king_of_the_hill:
		if (type_description)
		{
			type_description->widget_text_set_from_screen(_text_game_type_description_king_of_the_hill);
		}
		if (type_name)
		{
			type_name->widget_text_set_from_screen(_text_game_type_name_king_of_the_hill);
		}
		if (bitmap)
		{
			bitmap_widget_set_frame((c_ui_image *)bitmap, _game_type_row_king_of_the_hill);
		}
		break;
	case _saved_game_type_race:
	case _saved_game_type_juggernaut:
	case _saved_game_type_headhunter:
		if (type_description)
		{
			type_description->widget_text_set_from_screen(_text_game_type_description_juggernaut);
		}
		if (type_name)
		{
			type_name->widget_text_set_from_screen(_text_game_type_name_juggernaut);
		}
		if (bitmap)
		{
			bitmap_widget_set_frame((c_ui_image *)bitmap, _game_type_row_juggernaut);
		}
		break;
	case _saved_game_type_territories:
		if (type_description)
		{
			type_description->widget_text_set_from_screen(_text_game_type_description_territories);
		}
		if (type_name)
		{
			type_name->widget_text_set_from_screen(_text_game_type_name_territories);
		}
		if (bitmap)
		{
			bitmap_widget_set_frame((c_ui_image *)bitmap, _game_type_row_territories);
		}
		break;
	}

	// the variant with the focus
	update_variant_info();
	// The list can now refresh after an edit or deletion.
	c_ui_widget::update_tree();
}
