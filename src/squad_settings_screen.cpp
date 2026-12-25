// @flags /O1 /Oi /Gr
/* The squad settings screen of the lobby: a list of what the leader of the squad can change, with the name, a
   description and a picture of the entry in focus. */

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

void global_preferences_get_lobby_difficulty(long *value);

/* These settings open separate screens defined in settings_and_options_screens.cpp. */
void squad_settings_open_maps(s_controller_reference **controller);

struct s_picture_widget_view;

/* A multiplayer map and, below it, a campaign level (level_catalog.cpp), for their pictures. */
struct s_map_definition_view
{
	long map_id;
	byte unknown04[4];
	long bitmap_tag_index;
};

struct s_variant_definition_view
{
	byte unknown00[0xc];
	long bitmap_tag_index;
};



/* The list of settings. Its items are 0 the map, 1 the kind of game, 2 the campaign level, 3 the difficulty,
   4 the rules of the variant, 6 a switch to the campaign, 7 a switch to a custom game, 8 matchmaking and 9
   another playlist. */
class c_squad_setting_list : public c_ui_item_list
{
public:
	c_squad_setting_list(word user_flags);

	/* An event of type 6 opens the matchmaking playlists. */
	virtual bool handle_event(s_widget_event *event);
	virtual void *get_item_data() { return items; }
	virtual long get_item_count();
	virtual void bind_item_row(c_ui_widget *item, long unused);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[7];
	c_list_item_handler handler;
};

class c_squad_settings_screen : public c_ui_screen
{
public:
	c_squad_settings_screen(long channel, long window_slot, word user_flags);

	/* Shows the name, description, value and picture of the setting in focus. */
	virtual void update_tree();
	/* A press of X (button 2) opens the privacy setting unless the lobby is offline. */
	virtual bool handle_event(s_widget_event *event);
	virtual void load(void *parameters);
	virtual screen_load_proc get_load_proc();

	c_squad_setting_list list;
};

long squad_settings_get_focused_item(c_squad_setting_list *list);

// Creates the squad settings screen and hands it to its window.
// @retail 0x2bbacb
c_ui_screen *__stdcall squad_settings_screen_load(s_screen_parameters *parameters)
{
	c_squad_settings_screen *screen = new c_squad_settings_screen(parameters->channel, parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2bbb07
c_squad_settings_screen::c_squad_settings_screen(long channel, long window_slot, word user_flags) :
	c_ui_screen(0x17, channel, window_slot, user_flags),
	list(user_flags)
{
}

// @retail 0x2bbb3a deleting c_squad_settings_screen
// @retail 0x2bbb58 destructor c_squad_settings_screen

/* Builds the screen around its list. Text 1 depends on whether the lobby is offline. The unused
   definition_index is there to match the original's code. */
// @retail 0x2bbb6d
void c_squad_settings_screen::load(void *parameters)
{
	volatile long definition_index = ui_definition_get_screen_tag(screen_id);
	s_screen_layout layout =
	{
		0,
		1,
		{
			{ 0, 0, &list, 0 }
		}
	};
	c_label_widget_base *text;

	build(&layout);
	focus_first_child(&list);
	c_ui_widget::initialize();
	text = (c_label_widget_base *)find_child(_ui_widget_label, 1, false);
	if (text)
	{
		if (session_lobby_is_offline())
		{
			text->widget_text_set_from_screen(0xb0005f9);
		}
		else
		{
			text->widget_text_set_from_screen(0xa0005f8);
		}
	}
}

// @retail 0x2bb299
screen_load_proc c_squad_settings_screen::get_load_proc()
{
	return squad_settings_screen_load;
}

/* The map or level definition supplies its picture and the screen bitmaps supply the other frames. */
// @retail 0x2bbbf6
void c_squad_settings_screen::update_tree()
{
	long setting = squad_settings_get_focused_item(&list);
	c_label_widget_base *name_text = (c_label_widget_base *)find_child(_ui_widget_label, 2, false);
	c_label_widget_base *description_text = (c_label_widget_base *)find_child(_ui_widget_label, 3, false);
	c_label_widget_base *value_text = (c_label_widget_base *)find_child(_ui_widget_label, 4, false);
	s_picture_widget_view *bitmap = (s_picture_widget_view *)find_child(_ui_widget_image, 4, false);
	long name;
	long description;
	long value;
	long bitmap_index = 0;
	long campaign_id;
	long map_id;
	bool valid = session_lobby_get_map(&campaign_id, &map_id);

	if (bitmap)
	{
		bitmap_widget_set_bitmap(bitmap, 0);
	}
	switch (setting)
	{
	case 0:
		name = 0xf0005e0;
		description = 0xb0005ec;
		value = 0x30005f4;
		if (valid && bitmap)
		{
			s_map_definition_view *map = (s_map_definition_view *)level_find_multiplayer_map(map_id);

			if (map)
			{
				bitmap_widget_set_bitmap(bitmap, bitmap_tag_get_bitmap(map->bitmap_tag_index, 0));
			}
		}
		break;
	case 1:
	{
		s_game_variant *variant;

		name = 0x130005e1;
		description = 0xf0005ed;
		value = 0x700055d;
		variant = (s_game_variant *)network_session_interface_get_game_variant();
		if (bitmap && variant && variant->engine_type)
		{
			long index;

			switch (variant->engine_type)
			{
			case _match_engine_capture_the_flag:
				index = 6;
				break;
			case _match_engine_slayer:
				index = 0;
				break;
			case _match_engine_oddball:
				index = 3;
				break;
			case _match_engine_king_of_the_hill:
				index = 1;
				break;
			case _match_engine_juggernaut:
				index = 4;
				break;
			case _match_engine_territories:
				index = 8;
				break;
			case _match_engine_assault:
				index = 7;
				break;
			default:
				goto done;
			}
			bitmap_widget_set_screen_bitmap(1, bitmap, index);
		}
		break;
	}
	case 2:
		name = 0x110005e2;
		description = 0xd0005ee;
		value = 0x50005f5;
		if (valid && bitmap)
		{
			s_variant_definition_view *definition = (s_variant_definition_view *)level_find_campaign_definition(map_id);

			if (definition)
			{
				bitmap_widget_set_bitmap(bitmap, bitmap_tag_get_bitmap(definition->bitmap_tag_index, 0));
			}
		}
		goto done;
	case 3:
	{
		short difficulty;

		name = 0x160005e3;
		description = 0x120005ef;
		value = 0xa0005f6;
		difficulty = network_session_interface_get_campaign_difficulty();
		if (bitmap)
		{
			long index;

			switch (difficulty)
			{
			case 0:
				index = 0;
				break;
			case 1:
				index = 1;
				break;
			case 2:
				index = 2;
				break;
			case 3:
				index = 3;
				break;
			default:
				goto done;
			}
			bitmap_widget_set_screen_bitmap(0, bitmap, index);
		}
		goto done;
	}
	case 4:
		name = 0x120005df;
		description = 0xf0005ed;
		value = 0x700055d;
		bitmap_index = 2;
		break;
	case 6:
		name = 0x130005e8;
		description = 0xe0005db;
		bitmap_index = 7;
		value = 0;
		break;
	case 7:
		name = 0x1a0005e7;
		description = 0x120005dd;
		bitmap_index = 6;
		value = 0;
		break;
	case 8:
		name = 0x180005e9;
		description = 0x130005dc;
		bitmap_index = 0;
		value = 0;
		break;
	case 9:
		name = 0x120005e5;
		description = 0xe0005f1;
		value = 0x60005f7;
		bitmap_index = 4;
		break;
	default:
		name = 0;
		description = 0;
		bitmap_index = 0;
		value = 0;
		break;
	}
done:
	if (name_text)
	{
		name_text->widget_text_set_from_screen(name);
	}
	if (description_text)
	{
		description_text->widget_text_set_from_screen(description);
	}
	if (value_text)
	{
		value_text->widget_text_set_from_screen(value);
	}
	if (bitmap)
	{
		bitmap_widget_set_frame(bitmap, (short)bitmap_index);
	}
	c_ui_widget::update_tree();
}

// @retail 0x2bbed0
bool c_squad_settings_screen::handle_event(s_widget_event *event)
{
	if (event->type == _widget_event_button && event->param == _gamepad_button_x && !session_lobby_is_offline())
	{
		squad_settings_open_privacy((s_controller_reference **)&event);
		return true;
	}
	return c_ui_screen::handle_event(event);
}

/* Returns the setting (see c_squad_setting_list) that is in focus in the list, or NONE. */
// @retail 0x2bbaad
long squad_settings_get_focused_item(c_squad_setting_list *list)
{
	s_list_item_datum *datum = (s_list_item_datum *)record_pool_lookup(list->data, list->get_focused_datum());

	if (datum)
	{
		return datum->item;
	}
	return NONE;
}

/* Fills the list for the mode of the lobby: the campaign on one machine (0), by system link (2) or online
   (4), a custom game in the same three ways (1, 3 and 5), or matchmaking (6). */
// @retail 0x2bb4d2
c_squad_setting_list::c_squad_setting_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_squad_setting_list::handle_item)
{
	long state = session_lobby_get_mode();

	data = user_interface_data_new("squad setting list", 10, 4);
	record_pool_activate(data);
	switch (state)
	{
	case 0:
	case 2:
		list_item_add(this, 2);
		list_item_add(this, 3);
		list_item_add(this, 7);
		break;
	case 1:
	case 3:
		list_item_add(this, 0);
		list_item_add(this, 1);
		list_item_add(this, 4);
		list_item_add(this, 6);
		break;
	case 4:
		list_item_add(this, 2);
		list_item_add(this, 3);
		list_item_add(this, 7);
		list_item_add(this, 8);
		break;
	case 5:
		list_item_add(this, 0);
		list_item_add(this, 1);
		list_item_add(this, 4);
		list_item_add(this, 6);
		list_item_add(this, 8);
		break;
	case 6:
		list_item_add(this, 9);
		list_item_add(this, 6);
		list_item_add(this, 7);
		break;
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2bb295
long c_squad_setting_list::get_item_count()
{
	return 7;
}

/* Sets the text of an entry of the list. */
// @retail 0x2bb74f
void c_squad_setting_list::bind_item_row(c_ui_widget *item, long unused)
{
	s_list_item_text table[9];

	table[0].item = 0;
	table[0].string_handle = 0xa0005d3;
	table[1].item = 1;
	table[1].string_handle = 0xe0005d4;
	table[2].item = 2;
	table[2].string_handle = 0xc0005d5;
	table[3].item = 3;
	table[3].string_handle = 0x110005d6;
	table[4].item = 4;
	table[4].string_handle = 0xd00042a;
	table[5].item = 6;
	table[5].string_handle = 0xe0005db;
	table[6].item = 7;
	table[6].string_handle = 0x120005dd;
	table[7].item = 8;
	table[7].string_handle = 0x130005dc;
	table[8].item = 9;
	table[8].string_handle = 0xd0005d8;
	list_item_set_table_text(this, item, table, 0, 9);
}

/* Opens the rules that belong to the kind of game of the session's variant. */
// @retail 0x2bb978
void squad_settings_open_variant_rules(s_controller_reference **controller)
{
	s_game_variant *variant = (s_game_variant *)network_session_interface_get_game_variant();
	long type;

	switch (variant->engine_type)
	{
	case _match_engine_capture_the_flag:
		type = 0x16;
		break;
	case _match_engine_slayer:
		type = 0x17;
		break;
	case _match_engine_oddball:
		type = 0x18;
		break;
	case _match_engine_king_of_the_hill:
		type = 0x19;
		break;
	case _match_engine_juggernaut:
		type = 0x1c;
		break;
	case _match_engine_territories:
		type = 0x1d;
		break;
	case _match_engine_assault:
		type = 0x1e;
		break;
	default:
		return;
	}
	variant_category_screen_open(type, 3, 4, 1 << (*controller)->controller_index);
}

/* Switches the lobby to the campaign, with the difficulty from the preferences, and closes the screen. While
   online play is required it shows a message instead. */
// @retail 0x2bba01
void __stdcall squad_settings_switch_to_campaign(c_squad_setting_list *list, s_controller_reference **controller)
{
	if (g_window_manager.requires_online_play)
	{
		dialog_ok_show(1, 0x32, 4, 1 << (*controller)->controller_index, 0, 0);
	}
	else
	{
		long value;

		session_lobby_reset_settings();
		session_lobby_initialize_game(0);
		global_preferences_get_lobby_difficulty(&value);
		window_manager_set_campaign_difficulty(value);
		g_window_manager.is_campaign_resume_requested = false;
		session_lobby_set_difficulty((short)value);
		list->get_screen()->start_animation(3);
	}
}

// Switches to a custom game and closes the screen. If the last map or variant is unavailable,
// the first multiplayer map or the default rules take its place.
// @retail 0x2bba66
void __stdcall squad_settings_select_custom_game(c_squad_setting_list *list)
{
	session_lobby_reset_settings();
	session_lobby_initialize_game(2);
	session_lobby_restore_custom_game();
	list->get_screen()->start_animation(3);
}

// Opens the matchmaking playlists and closes the screen.
// @retail 0x2bba8c
void __stdcall squad_settings_open_matchmaking(c_squad_setting_list *list, s_controller_reference **controller)
{
	playlist_listing_screen_open((*controller)->controller_index, true);
	list->get_screen()->start_animation(3);
}

/* The original uses squad_settings_open_matchmaking for both playlist choices. */
void __stdcall squad_settings_change_playlist(c_squad_setting_list *list, s_controller_reference **controller)
{
	playlist_listing_screen_open((*controller)->controller_index, true);
	list->get_screen()->start_animation(3);
}

// @retail 0x2bb7dd
bool c_squad_setting_list::handle_event(s_widget_event *event)
{
	if (event->type == 6)
	{
		squad_settings_open_matchmaking(this, (s_controller_reference **)&event);
	}
	return ((c_widget *)this)->c_widget::handle_event((s_widget_event *)event);
}

/* The low 16 bits of the selection identify a list record. Its item number selects the setting or mode. */
// @retail 0x2bb801
void c_squad_setting_list::handle_item(s_controller_reference **controller, long *item)
{
	if (*item != NONE)
	{
		s_list_item_datum *datum = &((s_list_item_datum *)data->data)[*item & 0xffff];

		switch (datum->item)
		{
		case 0:
			squad_settings_open_maps(controller);
			break;
		case 1:
			squad_settings_open_game_types(controller);
			break;
		case 2:
			squad_settings_open_levels(controller);
			break;
		case 3:
			squad_settings_open_difficulty(controller);
			break;
		case 4:
			squad_settings_open_variant_rules(controller);
			break;
		case 6:
			squad_settings_switch_to_campaign(this, controller);
			break;
		case 7:
			squad_settings_select_custom_game(this);
			break;
		case 8:
			squad_settings_open_matchmaking(this, controller);
			break;
		case 9:
			squad_settings_change_playlist(this, controller);
			break;
		default:
			__assume(0);
		}
	}
}
