// @flags /O1 /Oi /Gr
/* The squad settings screen of the lobby: a list of what the leader of the squad can change, with the name, a
   description and a picture of the entry in focus. Start at squad_settings_screen_load for the screen
   and c_squad_setting_list::handle_item, at the end, for what each choice does. */

#include "saved_game_variant_types.h"
#include <string.h>
#include "base_definitions.h"
#include "window_channels.h"
#include "globals.h"
#include "screen_widgets.h"
#include "dialog_screens.h"
#include "user_interface_lists.h"
#include "ui_widget_base.h"
#include "squad_settings_screen.h"
#include "screen_parameters.h"
#include "session_local_users.h"
#include "session_lobby.h"
#include "window_manager.h"
#include "profile_and_variant_screens.h"
#include "settings_and_options_screens.h"
#include "bitmap_tag_lookups.h"
#include "level_catalog.h"
#include "record_pool.h"
#include "settings_menu_rows.h"
#include "game_loop.h"
#include "screen_ids.h"
#include "level_definitions.h"

void global_preferences_get_lobby_difficulty(long *difficulty);

/* Open the map selection screen for the controller that chose the setting.
   This submenu is defined in settings_and_options_screens.cpp. */
void squad_settings_open_maps(s_widget_event_header **controller);

/* What each row of the list changes. Setting IDs skip 5. The nine entries in the text table are packed consecutively. */
enum e_squad_setting
{
	_squad_setting_map = 0,
	_squad_setting_game_type,
	_squad_setting_level,
	_squad_setting_difficulty,
	_squad_setting_variant_rules,
	_squad_setting_switch_to_campaign = 6,
	_squad_setting_switch_to_custom_game,
	_squad_setting_switch_to_matchmaking,
	_squad_setting_playlist
};

/* The texts of the rows in the list. The three rows that switch lobby modes use theirs as the description too. */
enum
{
	_text_squad_setting_map = 0xa0005d3,
	_text_squad_setting_game_type = 0xe0005d4,
	_text_squad_setting_level = 0xc0005d5,
	_text_squad_setting_difficulty = 0x110005d6,
	_text_squad_setting_playlist = 0xd0005d8,
	_text_squad_setting_campaign = 0xe0005db,
	_text_squad_setting_matchmaking = 0x130005dc,
	_text_squad_setting_custom_game = 0x120005dd,
	_text_squad_setting_variant_rules = 0xd00042a
};

/* What the screen tells of the setting in focus: its name, a description and a line below it. */
enum
{
	_text_squad_name_variant_rules = 0x120005df,
	_text_squad_name_map = 0xf0005e0,
	_text_squad_name_game_type = 0x130005e1,
	_text_squad_name_level = 0x110005e2,
	_text_squad_name_difficulty = 0x160005e3,
	_text_squad_name_playlist = 0x120005e5,
	_text_squad_name_custom_game = 0x1a0005e7,
	_text_squad_name_campaign = 0x130005e8,
	_text_squad_name_matchmaking = 0x180005e9,

	_text_squad_description_map = 0xb0005ec,
	_text_squad_description_variant = 0xf0005ed,
	_text_squad_description_level = 0xd0005ee,
	_text_squad_description_difficulty = 0x120005ef,
	_text_squad_description_playlist = 0xe0005f1,

	_text_squad_line_variant = 0x700055d,
	_text_squad_line_map = 0x30005f4,
	_text_squad_line_level = 0x50005f5,
	_text_squad_line_difficulty = 0xa0005f6,
	_text_squad_line_playlist = 0x60005f7,

	_text_squad_buttons_networked = 0xa0005f8,	/* X opens the privacy setting */
	_text_squad_buttons_offline = 0xb0005f9
};

/* The bitmaps of the screen that hold the pictures of difficulties and game types, and the frames of the picture
   widget's own bitmap for the settings that have only one picture. */
enum
{
	_squad_bitmap_difficulties = 0,
	_squad_bitmap_game_types,

	_squad_picture_matchmaking = 0,
	_squad_picture_variant_rules = 2,
	_squad_picture_playlist = 4,
	_squad_picture_custom_game = 6,
	_squad_picture_campaign = 7
};

/* The screen's own texts and its picture, by their numbers in the screen definition. */
enum
{
	_squad_label_buttons = 1,
	_squad_label_name,
	_squad_label_description,
	_squad_label_line,

	_squad_image_picture = 4
};

enum
{
	k_squad_settings_pane_count = 1,
	k_squad_setting_count = 9,
	k_squad_setting_pool_capacity = 10, /* room in the list for more than any mode of the lobby puts there */
	k_visible_squad_setting_count = 7
};

/* The list of settings, an e_squad_setting each. */
class c_squad_setting_list : public c_ui_item_list
{
public:
	c_squad_setting_list(word user_flags);

	/* Handle list input and return true if the usual list handler handles the event.
	   A continue event opens the matchmaking playlists before passing to the parent. */
	virtual bool handle_event(s_widget_event *event);
	virtual void *get_item_data() { return items; }
	virtual long get_item_count();
	virtual void bind_item_row(c_ui_widget *item, long unused);

	/* Open the chosen setting or switch lobby modes.
	   datum_index identifies the chosen row's record in the list's pool. */
	void handle_item(s_widget_event_header **controller, long *datum_index);

	c_ui_list_entry items[k_visible_squad_setting_count];
	c_list_item_handler handler;
};

/* The screen with its list and the texts and the picture for the setting in focus. */
class c_squad_settings_screen : public c_ui_screen
{
public:
	c_squad_settings_screen(long channel, long window_slot, word user_flags);

	/* Shows the name, the description, the line below it and the picture of the setting in focus. */
	virtual void update_tree();
	/* Return true if this screen or its base screen handles the event.
	   X opens the privacy setting unless the lobby is offline. */
	virtual bool handle_event(s_widget_event *event);
	virtual void load(void *parameters);
	virtual screen_load_proc get_load_proc();

	c_squad_setting_list list;
};

long squad_settings_get_focused_item(c_squad_setting_list *list);

// Creates the squad settings screen, hands it to its window and returns it.
// @retail 0x2bbacb
c_ui_screen *__stdcall squad_settings_screen_load(s_screen_parameters *parameters)
{
	c_squad_settings_screen *screen = new c_squad_settings_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Constructs the squad settings screen and its list of choices.
// The request names the channel and window to open in and the controllers that may use it,
// one bit each in user_flags.
// @retail 0x2bbb07
c_squad_settings_screen::c_squad_settings_screen(long channel, long window_slot, word user_flags) :
	c_ui_screen(_screen_party_options, channel, window_slot, user_flags),
	list(user_flags)
{
}

// @retail 0x2bbb3a deleting c_squad_settings_screen
// @retail 0x2bbb58 destructor c_squad_settings_screen

/* Builds the screen with its list and shows which buttons work. X for privacy is among them unless the lobby is offline.
   The unused screen definition index is stored in a volatile variable to match the original's code. */
// @retail 0x2bbb6d
void c_squad_settings_screen::load(void *parameters)
{
	volatile long definition_index = ui_definition_get_screen_tag(screen_id);
	s_screen_layout layout =
	{
		0,
		k_squad_settings_pane_count,
		{
			{ 0, 0, &list, 0 }
		}
	};
	c_label_widget_base *text;

	build(&layout);
	focus_first_child(&list);
	c_ui_widget::initialize();
	text = (c_label_widget_base *)find_child(_ui_widget_label, _squad_label_buttons, false);
	if (text)
	{
		if (session_lobby_is_offline())
		{
			text->widget_text_set_from_screen(_text_squad_buttons_offline);
		}
		else
		{
			text->widget_text_set_from_screen(_text_squad_buttons_networked);
		}
	}
}

// Returns squad_settings_screen_load, with which the screen history can make this screen again.
// @retail 0x2bb299
screen_load_proc c_squad_settings_screen::get_load_proc()
{
	return squad_settings_screen_load;
}

/* Shows the setting in focus. The definition of a map or level has its picture. The other pictures are frames of
   bitmaps that belong to the screen. */
// @retail 0x2bbbf6
void c_squad_settings_screen::update_tree()
{
	long setting = squad_settings_get_focused_item(&list);
	c_label_widget_base *name_text = (c_label_widget_base *)find_child(_ui_widget_label, _squad_label_name, false);
	c_label_widget_base *description_text = (c_label_widget_base *)find_child(_ui_widget_label, _squad_label_description, false);
	c_label_widget_base *line_text = (c_label_widget_base *)find_child(_ui_widget_label, _squad_label_line, false);
	c_ui_image *bitmap = (c_ui_image *)find_child(_ui_widget_image, _squad_image_picture, false);
	long name;
	long description;
	long line;
	long frame_index = 0;
	long campaign_id;
	long map_id;
	bool has_map = session_lobby_get_map(&campaign_id, &map_id);

	// The widget drops the previous setting's picture.
	if (bitmap)
	{
		bitmap_widget_set_bitmap(bitmap, 0);
	}

	/* A supplied bitmap takes precedence over the widget's own frame, which is set at done. */
	switch (setting)
	{
	case _squad_setting_map:
		name = _text_squad_name_map;
		description = _text_squad_description_map;
		line = _text_squad_line_map;
		if (has_map && bitmap)
		{
			s_multiplayer_level_entry *map = level_find_multiplayer_map(map_id);

			if (map)
			{
				bitmap_widget_set_bitmap(bitmap, bitmap_tag_get_bitmap(map->picture.tag_index, 0));
			}
		}
		break;
	case _squad_setting_game_type:
	{
		s_game_variant *variant;

		name = _text_squad_name_game_type;
		description = _text_squad_description_variant;
		line = _text_squad_line_variant;
		variant = (s_game_variant *)network_session_interface_get_game_variant();
		if (bitmap && variant && variant->engine_type)
		{
			long index;

			// Game type icons skip frames 2 and 5.
			switch (variant->engine_type)
			{
			case _match_engine_capture_the_flag:
				index = _game_type_row_capture_the_flag;
				break;
			case _match_engine_slayer:
				index = _game_type_row_slayer;
				break;
			case _match_engine_oddball:
				index = _game_type_row_oddball;
				break;
			case _match_engine_king_of_the_hill:
				index = _game_type_row_king_of_the_hill;
				break;
			case _match_engine_juggernaut:
				index = _game_type_row_juggernaut;
				break;
			case _match_engine_territories:
				index = _game_type_row_territories;
				break;
			case _match_engine_assault:
				index = _game_type_row_assault;
				break;
			default:
				goto done;
			}
			bitmap_widget_set_screen_bitmap(_squad_bitmap_game_types, bitmap, index);
		}
		break;
	}
	case _squad_setting_level:
		name = _text_squad_name_level;
		description = _text_squad_description_level;
		line = _text_squad_line_level;
		// The map ID alone selects the campaign level preview.
		if (has_map && bitmap)
		{
			s_campaign_level_entry *definition = level_find_campaign_definition(map_id);

			if (definition)
			{
				bitmap_widget_set_bitmap(bitmap, bitmap_tag_get_bitmap(definition->picture.tag_index, 0));
			}
		}
		goto done;
	case _squad_setting_difficulty:
	{
		short difficulty;

		name = _text_squad_name_difficulty;
		description = _text_squad_description_difficulty;
		line = _text_squad_line_difficulty;
		difficulty = network_session_interface_get_campaign_difficulty();
		if (bitmap)
		{
			long index;

			// Each campaign difficulty doubles as its picture's frame number.
			switch (difficulty)
			{
			case _game_difficulty_easy:
				index = _game_difficulty_easy;
				break;
			case _game_difficulty_normal:
				index = _game_difficulty_normal;
				break;
			case _game_difficulty_heroic:
				index = _game_difficulty_heroic;
				break;
			case _game_difficulty_legendary:
				index = _game_difficulty_legendary;
				break;
			default:
				goto done;
			}
			bitmap_widget_set_screen_bitmap(_squad_bitmap_difficulties, bitmap, index);
		}
		goto done;
	}
	case _squad_setting_variant_rules:
		name = _text_squad_name_variant_rules;
		description = _text_squad_description_variant;
		line = _text_squad_line_variant;
		frame_index = _squad_picture_variant_rules;
		break;
	// The three lobby switches leave the line below the description empty.
	case _squad_setting_switch_to_campaign:
		name = _text_squad_name_campaign;
		description = _text_squad_setting_campaign;
		frame_index = _squad_picture_campaign;
		line = 0;
		break;
	case _squad_setting_switch_to_custom_game:
		name = _text_squad_name_custom_game;
		description = _text_squad_setting_custom_game;
		frame_index = _squad_picture_custom_game;
		line = 0;
		break;
	case _squad_setting_switch_to_matchmaking:
		name = _text_squad_name_matchmaking;
		description = _text_squad_setting_matchmaking;
		frame_index = _squad_picture_matchmaking;
		line = 0;
		break;
	case _squad_setting_playlist:
		name = _text_squad_name_playlist;
		description = _text_squad_description_playlist;
		line = _text_squad_line_playlist;
		frame_index = _squad_picture_playlist;
		break;
	default:
		name = 0;
		description = 0;
		frame_index = 0;
		line = 0;
		break;
	}

	/* Show them. A setting without a line of its own clears that text. */
done:
	if (name_text)
	{
		name_text->widget_text_set_from_screen(name);
	}
	if (description_text)
	{
		description_text->widget_text_set_from_screen(description);
	}
	if (line_text)
	{
		line_text->widget_text_set_from_screen(line);
	}
	if (bitmap)
	{
		bitmap_widget_set_frame(bitmap, (short)frame_index);
	}
	c_ui_widget::update_tree();
}

// Handles screen input and returns true if this screen or its base screen uses the event.
// X opens the privacy setting unless the lobby is offline. Other input goes to the base screen.
// @retail 0x2bbed0
bool c_squad_settings_screen::handle_event(s_widget_event *event)
{
	if (event->type == _widget_event_button && event->param == _gamepad_button_x && !session_lobby_is_offline())
	{
		// The event stands in for the controller reference. Both begin with the same two fields.
		squad_settings_open_privacy((s_widget_event_header **)&event);
		return true;
	}
	return c_ui_screen::handle_event(event);
}

/* Returns the e_squad_setting that is in focus in the list, or NONE. */
// @retail 0x2bbaad
long squad_settings_get_focused_item(c_squad_setting_list *list)
{
	s_list_item_record *datum = (s_list_item_record *)record_pool_lookup(list->data, list->get_focused_datum());

	if (datum)
	{
		return datum->item;
	}
	return NONE;
}

/* Fills the list with the settings that go with the mode of the lobby. */
// @retail 0x2bb4d2
c_squad_setting_list::c_squad_setting_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_squad_setting_list::handle_item)
{
	long mode = session_lobby_get_mode();

	data = user_interface_data_new("squad setting list", k_squad_setting_pool_capacity, sizeof(s_list_item_record));
	record_pool_activate(data);
	switch (mode)
	{
	case _lobby_mode_local_campaign:
	case _lobby_mode_system_link_campaign:
		list_item_add(this, _squad_setting_level);
		list_item_add(this, _squad_setting_difficulty);
		list_item_add(this, _squad_setting_switch_to_custom_game);
		break;
	case _lobby_mode_local_custom_game:
	case _lobby_mode_system_link_custom_game:
		list_item_add(this, _squad_setting_map);
		list_item_add(this, _squad_setting_game_type);
		list_item_add(this, _squad_setting_variant_rules);
		list_item_add(this, _squad_setting_switch_to_campaign);
		break;
	case _lobby_mode_online_campaign:
		list_item_add(this, _squad_setting_level);
		list_item_add(this, _squad_setting_difficulty);
		list_item_add(this, _squad_setting_switch_to_custom_game);
		list_item_add(this, _squad_setting_switch_to_matchmaking);
		break;
	case _lobby_mode_online_custom_game:
		list_item_add(this, _squad_setting_map);
		list_item_add(this, _squad_setting_game_type);
		list_item_add(this, _squad_setting_variant_rules);
		list_item_add(this, _squad_setting_switch_to_campaign);
		list_item_add(this, _squad_setting_switch_to_matchmaking);
		break;
	case _lobby_mode_matchmaking:
		list_item_add(this, _squad_setting_playlist);
		list_item_add(this, _squad_setting_switch_to_campaign);
		list_item_add(this, _squad_setting_switch_to_custom_game);
		break;
	}
	delegate_register(&item_handlers, &handler);
}

// Returns the number of rows on the screen, not the number of settings in the list.
// @retail 0x2bb295
long c_squad_setting_list::get_item_count()
{
	return k_visible_squad_setting_count;
}

/* Sets the text of a row to the name of its setting. The table pairs the settings with their texts. */
// @retail 0x2bb74f
void c_squad_setting_list::bind_item_row(c_ui_widget *item, long unused)
{
	s_list_item_text table[k_squad_setting_count];

	table[0].item = _squad_setting_map;
	table[0].string_handle = _text_squad_setting_map;
	table[1].item = _squad_setting_game_type;
	table[1].string_handle = _text_squad_setting_game_type;
	table[2].item = _squad_setting_level;
	table[2].string_handle = _text_squad_setting_level;
	table[3].item = _squad_setting_difficulty;
	table[3].string_handle = _text_squad_setting_difficulty;
	table[4].item = _squad_setting_variant_rules;
	table[4].string_handle = _text_squad_setting_variant_rules;
	table[5].item = _squad_setting_switch_to_campaign;
	table[5].string_handle = _text_squad_setting_campaign;
	table[6].item = _squad_setting_switch_to_custom_game;
	table[6].string_handle = _text_squad_setting_custom_game;
	table[7].item = _squad_setting_switch_to_matchmaking;
	table[7].string_handle = _text_squad_setting_matchmaking;
	table[8].item = _squad_setting_playlist;
	table[8].string_handle = _text_squad_setting_playlist;
	list_item_set_table_text(this, item, table, 0, k_squad_setting_count);
}

/* Opens the rules for the game type of the session's variant. The session must have a variant.
   An unrecognized game type opens no screen. */
// @retail 0x2bb978
void squad_settings_open_variant_rules(s_widget_event_header **controller)
{
	s_game_variant *variant = (s_game_variant *)network_session_interface_get_game_variant();
	long page;

	switch (variant->engine_type)
	{
	case _match_engine_capture_the_flag:
		page = k_first_variant_lobby_page + _variant_page_type_capture_the_flag;
		break;
	case _match_engine_slayer:
		page = k_first_variant_lobby_page + _variant_page_type_slayer;
		break;
	case _match_engine_oddball:
		page = k_first_variant_lobby_page + _variant_page_type_oddball;
		break;
	case _match_engine_king_of_the_hill:
		page = k_first_variant_lobby_page + _variant_page_type_king_of_the_hill;
		break;
	case _match_engine_juggernaut:
		page = k_first_variant_lobby_page + _variant_page_type_juggernaut;
		break;
	case _match_engine_territories:
		page = k_first_variant_lobby_page + _variant_page_type_territories;
		break;
	case _match_engine_assault:
		page = k_first_variant_lobby_page + _variant_page_type_assault;
		break;
	default:
		return;
	}
	variant_category_screen_open(page, _window_channel_submenu, k_window_channel_shared_window,
		1 << (*controller)->controller_index);
}

/* Switches the lobby to the campaign, with the difficulty from the preferences, and closes the screen. While
   online play is required it shows a message instead. */
// @retail 0x2bba01
void __stdcall squad_settings_switch_to_campaign(c_squad_setting_list *list, s_widget_event_header **controller)
{
	if (g_window_manager.requires_online_play)
	{
		dialog_ok_show(_window_channel_dialog, _dialog_online_play_required, k_window_channel_shared_window,
			1 << (*controller)->controller_index, 0, 0);
	}
	else
	{
		long difficulty;

		session_lobby_reset_settings();
		session_lobby_initialize_game(_lobby_game_campaign);
		global_preferences_get_lobby_difficulty(&difficulty);
		window_manager_set_campaign_difficulty(difficulty);
		g_window_manager.is_campaign_resume_requested = false;
		session_lobby_set_difficulty((short)difficulty);
		list->get_screen()->start_animation(_widget_animation_close);
	}
}

// Switches to a custom game and closes the screen. If the last map or variant is unavailable,
// the first multiplayer map or the default rules take its place.
// @retail 0x2bba66
void __stdcall squad_settings_select_custom_game(c_squad_setting_list *list)
{
	session_lobby_reset_settings();
	session_lobby_initialize_game(_lobby_game_custom);
	session_lobby_restore_custom_game();
	list->get_screen()->start_animation(_widget_animation_close);
}

// Opens the matchmaking playlists and closes the screen.
// @retail 0x2bba8c
void __stdcall squad_settings_open_matchmaking(c_squad_setting_list *list, s_widget_event_header **controller)
{
	playlist_listing_screen_open((*controller)->controller_index, true);
	list->get_screen()->start_animation(_widget_animation_close);
}

/* Opens the matchmaking playlists and closes the screen, for a squad that is in matchmaking already.
   squad_settings_open_matchmaking does the same. Both stand to match the original's code. */
void __stdcall squad_settings_change_playlist(c_squad_setting_list *list, s_widget_event_header **controller)
{
	playlist_listing_screen_open((*controller)->controller_index, true);
	list->get_screen()->start_animation(_widget_animation_close);
}

// Passes every event to the usual list handler and returns true if that handler uses it.
// The continue event opens the matchmaking playlists first. No controller sends this event.
// c_widget::handle_event calls c_ui_item_list::handle_event.
// @retail 0x2bb7dd
bool c_squad_setting_list::handle_event(s_widget_event *event)
{
	if (event->type == _widget_event_continue)
	{
		squad_settings_open_matchmaking(this, (s_widget_event_header **)&event);
	}
	return ((c_widget *)this)->c_widget::handle_event(event);
}

/* Opens the screen of the chosen setting, or changes what the squad plays. */
// @retail 0x2bb801
void c_squad_setting_list::handle_item(s_widget_event_header **controller, long *datum_index)
{
	if (*datum_index != NONE)
	{
		s_list_item_record *datum = &((s_list_item_record *)data->data)[*datum_index & k_record_pool_index_mask];

		switch (datum->item)
		{
		case _squad_setting_map:
			squad_settings_open_maps(controller);
			break;
		case _squad_setting_game_type:
			squad_settings_open_game_types(controller);
			break;
		case _squad_setting_level:
			squad_settings_open_levels(controller);
			break;
		case _squad_setting_difficulty:
			squad_settings_open_difficulty(controller);
			break;
		case _squad_setting_variant_rules:
			squad_settings_open_variant_rules(controller);
			break;
		case _squad_setting_switch_to_campaign:
			squad_settings_switch_to_campaign(this, controller);
			break;
		case _squad_setting_switch_to_custom_game:
			squad_settings_select_custom_game(this);
			break;
		case _squad_setting_switch_to_matchmaking:
			squad_settings_open_matchmaking(this, controller);
			break;
		case _squad_setting_playlist:
			squad_settings_change_playlist(this, controller);
			break;
		default:
			__assume(0);
		}
	}
}
