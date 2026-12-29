// @flags /O1 /arch:SSE /Gr
/* The online Y menu and its three tabs: the friends, the members of the user's clan and the recent players.
   The menu also keeps the user's pending online messages for the lists of the tabs.
   Start at online_y_menu_open and c_online_y_menu_screen::load, which sets up the tabs at the end of the file. */

#include "base_definitions.h"
#include "ui_definition.h"
#include <xtl.h>
#include <xonline.h>
#include <stddef.h>
#include <string.h>
#include "globals.h"
#include "screen_widgets.h"
#include "user_interface_lists.h"
#include "window_channels.h"
#include "online_y_menu.h"
#include "online_player_status_texts.h"
#include "layout_checks.h"

#include "online_y_menu_screen.h"
#include "screen_parameters.h"
#include "ui_drawing_and_resources.h"
#include "window_manager.h"
#include "network_voice.h"
#include "friends_and_clan_lists.h"
#include "online_messages.h"
#include "player_slot_online_status.h"
#include "settings_and_options_screens.h"
#include "menu_screens.h"
#include "record_pool.h"
#include "player_slots.h"
#include "player_slot_state.h"
#include "unicode_string_format.h"
#include "name_buffer.h"
#include "widget_item_range.h"
#include "settings_menu_rows.h"
#include "ui_widgets.h"
#include "screen_ids.h"
#include "online_clan_name_cache.h"
#include "game_option_records.h"
#include "window_manager_variables.h"

#pragma intrinsic(memcpy)

// Sets the mask of controllers that can use this widget.
static inline void widget_set_user_flags(c_ui_widget *widget, word user_flags)
{
	widget->user_flags = user_flags;
}

/* The images of a tab, and the frames that they show. */
enum
{
	_tab_image_tab_bar = 1,         /* tells which tab is open, with the frames below */
	_tab_unused_icon = 4,
	_tab_image_voice = 5,
	_tab_image_online = 6,

	_tab_voice_frame_off = 3,
	_tab_voice_frame_on = 4,
	_tab_voice_frame_speakers = 5,
	_tab_online_frame = 0
};

/* The frames of _tab_image_tab_bar. */
enum
{
	_tab_bar_frame_friends = 0,
	_tab_bar_frame_clan,
	_tab_bar_frame_recent_players,
	k_y_menu_tab_count
};

/* Gives each tab the same screen definition as the Y menu, chosen according to whether the main menu is running. */
// @retail 0x23148e abstract
c_y_menu_tab_screen::c_y_menu_tab_screen(long channel, long window_slot, word user_flags) :
	c_ui_screen(g_window_manager_shell_mode == _map_type_main_menu ? _screen_online_menu_in_main_menu :
		_screen_online_menu_in_game, channel, window_slot, user_flags),
	shows_clan_rank(false)
{
}

/* The menu's view of s_player_properties, the settings of a player in a session. It reads clan_name, the
   clan's name, as wide text and highest_level as signed. */
struct s_y_menu_record_view
{
	wchar_t name[k_session_player_name_length];
	dword appearance[k_ui_appearance_words];
	word clan_name[k_clan_name_length];
	byte unknown70[0x7f - 0x70];
	char highest_level;
	byte unknown80[0x90 - 0x80];
};
CHECK_SIZE(s_y_menu_record_view, 0x90);
CHECK_OFFSET(s_y_menu_record_view, clan_name, 0x50);

struct s_player_profile;
struct s_player_properties;
struct s_player_clan_roster_entry;

/* Shows the user's display name with the rank in the clan (on the clan members tab) or the clan's name, and two
   icons: whether the user appears online, and how the user hears voices. Unless voices come through the
   speakers, the second one shows only while the user can talk. */
// @retail 0x2314ce
void c_y_menu_tab_screen::update_tree()
{
	c_ui_widget *voice_bitmap;
	c_ui_widget *online_bitmap;
	c_ui_widget *unused_icon;
	s_player_profile_settings profile;
	long profile_index;
	s_y_menu_record_view record;
	s_clan_membership membership;
	word clan_rank_name[(int)k_ui_text_capacity];
	word format[(int)k_ui_text_capacity];

	c_ui_widget::update_tree();
	voice_bitmap = find_child(_ui_widget_image, _tab_image_voice, false);
	online_bitmap = find_child(_ui_widget_image, _tab_image_online, false);
	unused_icon = find_child(_ui_widget_image, _tab_unused_icon, false);

	/* the user's look, name and rank or clan */
	s_widget_item item;

	// The slot getters fill these local views through pointers to the full records.
	player_slot_get_profile(get_controller_index(), (s_player_profile *)&profile, &profile_index);
	player_slot_get_session_record(get_controller_index(), NULL, (s_player_properties *)&record);
	widget_item_set_value_range(record.highest_level, &item);
	memcpy(item.appearance, record.appearance, sizeof(item.appearance));
	item.flags |= k_widget_item_has_appearance_flag;
	if (shows_clan_rank && player_slot_get_clan_roster_entry(get_controller_index(),
		(s_player_clan_roster_entry *)&membership))
	{
		clan_rank_name[0] = 0;
		format[0] = 0;
		clan_rank_get_name(membership.rank, clan_rank_name);
		ui_definition_get_string(_player_text_name_and_clan_rank, format);
		unicode_string_format(text.text, format, record.name, clan_rank_name);
	}
	else if (record.clan_name[0])
	{
		format[0] = 0;
		ui_definition_get_string(_player_text_name_and_clan, format);
		unicode_string_format(text.text, format, record.name, record.clan_name);
	}
	else
	{
		name_buffer_set((s_name_buffer *)text.text, record.name);
	}
	item.flags |= k_widget_item_has_text_flag;
	item.display_text = (long)text.text;
	widget_populate_item_groups(&item, this, 1);

	/* the icons */
	if (voice_bitmap)
	{
		if (profile.voice_output == _voice_output_speakers)
		{
			voice_bitmap->is_visible = true;
			bitmap_widget_set_frame((c_ui_image *)voice_bitmap, _tab_voice_frame_speakers);
		}
		else if (voice_port_can_talk(get_controller_index()))
		{
			voice_bitmap->is_visible = true;
			if (profile.voice_output == _voice_output_off)
			{
				bitmap_widget_set_frame((c_ui_image *)voice_bitmap, _tab_voice_frame_off);
			}
			else
			{
				bitmap_widget_set_frame((c_ui_image *)voice_bitmap, _tab_voice_frame_on);
			}
		}
		else
		{
			voice_bitmap->is_visible = false;
		}
	}
	if (unused_icon)
	{
		unused_icon->is_visible = false;
	}
	if (online_bitmap)
	{
		if (profile.appear_offline)
		{
			online_bitmap->is_visible = false;
		}
		else
		{
			bitmap_widget_set_frame((c_ui_image *)online_bitmap, _tab_online_frame);
			online_bitmap->is_visible = true;
		}
	}
}

/* Initializes the tab and its child widgets. The original uses this function for all three tabs. */
// @retail 0x2312b4
void c_y_menu_friends_screen::load(void *parameters)
{
	c_ui_widget::initialize();
}

// Builds the friends tab and its list before a controller is assigned.
// @retail 0x23169c
c_y_menu_friends_screen::c_y_menu_friends_screen(long channel, long window_slot, word user_flags) :
	c_y_menu_tab_screen(channel, window_slot, user_flags),
	controller_index(NONE),
	list(user_flags)
{
}

/* Destroy the tab and its list. The friends and clan members tabs share these destructors in the original. */
// @retail 0x2318a0 deleting c_y_menu_friends_screen
// @retail 0x2318bc destructor c_y_menu_friends_screen
// @retail 0x2316d0 destructor c_y_menu_friends_list

/* Handles X, B, Y and Back on the friends tab and returns true for those buttons.
   X opens friends options and lends them two buffers from the friends list.
   The buffers hold the typed gamertag and the recipients' account IDs.
   The visible rows stay untouched. B, Y and Back close the menu.
   Other events go to the base screen. */
// @retail 0x231703
bool c_y_menu_friends_screen::on_event(s_widget_event *event)
{
	if (event->type == _widget_event_button)
	{
		switch (event->param)
		{
		case _gamepad_button_b:
		case _gamepad_button_y:
		case _gamepad_button_back:
			window_manager_online_menu_close();
			return true;
		case _gamepad_button_x:
		{
			s_screen_parameters parameters;
			c_friends_options_screen *screen;

			parameters.unused0c = 0;
			screen_parameters_initialize(&parameters, 0, 0, 1 << event->controller_index,
				_window_channel_submenu, k_window_channel_shared_window, (long)friends_options_screen_load);
			screen = (c_friends_options_screen *)parameters.load(&parameters);
			if (screen)
			{
				list.name[0] = 0;
				screen->list.name = list.name;
				screen->list.recipient_buffer = list.recipient_ids;
				screen->list.recipient_capacity = k_message_recipient_limit;
				screen->list.source = list.data;
			}
			return true;
		}
		}
	}
	return c_ui_screen::on_event(event);
}

/* Sets up the clan tab to show the user's rank whenever the clan ID is known.
   The roster lookup can still be pending. Without a clan ID, the slot clears
   the clan name and the tab shows just the player's name. */
// @retail 0x231865
c_y_menu_clan_screen::c_y_menu_clan_screen(long channel, long window_slot, word user_flags) :
	c_y_menu_tab_screen(channel, window_slot, user_flags),
	controller_index(NONE),
	list(user_flags)
{
	shows_clan_rank = true;
}

/* Handles X, B, Y and Back on the clan tab and returns true for those buttons.
   X opens clan options when the user's clan is cached and otherwise plays the error sound.
   B, Y and Back close the menu. Other events go to the base screen. */
// @retail 0x2318d1
bool c_y_menu_clan_screen::on_event(s_widget_event *event)
{
	if (event->type == _widget_event_button)
	{
		switch (event->param)
		{
		case _gamepad_button_b:
		case _gamepad_button_y:
		case _gamepad_button_back:
			window_manager_online_menu_close();
			return true;
		case _gamepad_button_x:
		{
			s_local_clan_info clan_info;

			if (local_clan_get(&clan_info))
			{
				s_screen_parameters parameters;
				c_clan_options_screen *screen;

				parameters.unused0c = 0;
				screen_parameters_initialize(&parameters, 0, 0, 1 << event->controller_index,
					_window_channel_submenu, k_window_channel_shared_window, (long)clan_options_screen_load);
				screen = (c_clan_options_screen *)parameters.load(&parameters);
				if (screen)
				{
					list.name[0] = 0;
					screen->list.name = list.name;
					screen->list.recipient_buffer = list.recipient_ids;
					screen->list.recipient_capacity = k_message_recipient_limit;
					screen->list.source = list.data;
				}
			}
			else
			{
				ui_play_sound(_ui_sound_error);
			}
			return true;
		}
		}
	}
	return c_ui_screen::on_event(event);
}

// Builds the recent players tab and its copy of the cached players.
// @retail 0x23179c
c_y_menu_recent_players_screen::c_y_menu_recent_players_screen(long channel, long window_slot, word user_flags) :
	c_y_menu_tab_screen(channel, window_slot, user_flags),
	controller_index(NONE),
	list(user_flags)
{
}

// Destroys the Recent Players tab and its list.
// @retail 0x2317d2 deleting c_y_menu_recent_players_screen
// @retail 0x231826 destructor c_y_menu_recent_players_screen
// @retail 0x2317f0 destructor c_y_menu_recent_players_list

/* Closes the menu and returns true for B, Y and Back on the recent players tab.
   Other events go to the base screen. */
// @retail 0x23183b
bool c_y_menu_recent_players_screen::on_event(s_widget_event *event)
{
	if (event->type == _widget_event_button)
	{
		switch (event->param)
		{
		case _gamepad_button_b:
		case _gamepad_button_y:
		case _gamepad_button_back:
			window_manager_online_menu_close();
			return true;
		}
	}
	return c_ui_screen::on_event(event);
}

// Queues the Y menu in the requested window and returns it, or NULL if allocation fails.
// @retail 0x231995
c_ui_screen *__stdcall online_y_menu_open(s_screen_parameters *parameters)
{
	c_online_y_menu_screen *screen = new c_online_y_menu_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	if (screen)
	{
		screen->is_heap_allocated = true;
		screen->screen_queue_in_window(parameters);
	}
	return screen;
}

/* Builds the Y menu with its tab bar, three tabs and an empty message list.
   In a memory stage whose voice memory is for voice messages only (_voice_pool_mail), the menu selects
   its own voice pool until the screen is destroyed, even if allocation fails. */
// @retail 0x2319d6
c_online_y_menu_screen::c_online_y_menu_screen(long channel, long window_slot, word user_flags) :
	c_ui_screen(g_window_manager_shell_mode == _map_type_main_menu ? _screen_online_menu_in_main_menu :
		_screen_online_menu_in_game, channel, window_slot, user_flags),
	controller_index(NONE),
	tab_bar(user_flags),
	friends(channel, window_slot, user_flags),
	clan(channel, window_slot, user_flags),
	recent_players(channel, window_slot, user_flags),
	message_count(0)
{
	voice_initialize_menu_pool();
}

// Releases the menu voice pool.
// @retail 0x231a7b
c_online_y_menu_screen::~c_online_y_menu_screen()
{
	voice_dispose_menu_pool();
}

// @retail 0x231a5d deleting c_online_y_menu_screen

// Returns the function that opens the Y menu.
// @retail 0x2312bc
screen_load_proc c_online_y_menu_screen::get_load_proc()
{
	return online_y_menu_open;
}

/* Closes the menu: clears the menu's user and disposes of the friends and clan members lists. */
// @retail 0x231c8c
void c_online_y_menu_screen::dispose()
{
	c_ui_widget::dispose();
	window_manager_set_menu_user(0);
	friends_list_reset(true);
}

// Prepares all three tabs before the menu builds its layout.
// @retail 0x231ac4
void c_online_y_menu_screen::before_load()
{
	c_ui_screen *tab;

	tab = &friends;
	tab->before_load();
	tab = &clan;
	tab->before_load();
	tab = &recent_players;
	tab->before_load();
}

/* Deletes the plain messages from players on neither the friends list nor the clan members list. */
// @retail 0x231ca0
void online_y_menu_delete_strangers_messages(s_online_message_entry *messages, long count,
	c_online_y_menu_screen *screen)
{
	for (; count; count--, messages++)
	{
		XUID const *xuid = 0;
		// The inbox stores an XUID as two halves of the account ID followed by the flags.
		if (messages)
			xuid = (XUID const *)&messages->sender;

		if ((messages->flags & _online_message_plain_flag) && !friends_list_contains(xuid) &&
			!clan_members_list_contains(xuid))
		{
			online_message_delete(screen->controller_index, messages->message_id, false);
		}
	}
}

/* Refreshes the lists and messages. The icon of the tab bar shows which tab is open. Once both lists are ready, the
   menu makes one pass to delete plain messages from strangers. Without a cached clan, only the friends list need be ready. */
// @retail 0x231cea
void c_online_y_menu_screen::update_tree()
{
	c_ui_widget *current = tab_bar.focused;

	friends_lists_update();
	message_count = k_maximum_messages;
	online_messages_enumerate(controller_index, messages, &message_count);
	if (!strangers_messages_deleted && friends_list_is_ready() && clan_members_list_is_ready())
	{
		online_y_menu_delete_strangers_messages(messages, message_count, this);
		strangers_messages_deleted = true;
	}
	if (current)
	{
		c_ui_widget *bitmap = current->find_child(_ui_widget_image, _tab_image_tab_bar, false);

		if (bitmap)
		{
			short index;

			if (tab_is_current(&friends))
			{
				index = _tab_bar_frame_friends;
			}
			else if (tab_is_current(&clan))
			{
				index = _tab_bar_frame_clan;
			}
			else if (tab_is_current(&recent_players))
			{
				index = _tab_bar_frame_recent_players;
			}
			else
			{
				goto done;
			}
			bitmap_widget_set_frame((c_ui_image *)bitmap, index);
		}
	}
done:
	c_ui_widget::update_tree();
}

/* Sets up all three tabs of the online Y menu for the user and gives the friends list initial focus.
   Uses the first controller in the user flags, defaulting to controller 0. Reads the user's message summaries
   and clears the new message indicator. */
// @retail 0x231ae9
void c_online_y_menu_screen::load(void *parameters)
{
	word user_flags = ((s_screen_parameters *)parameters)->user_flags;

	if (user_flags & (1 << 0))
	{
		controller_index = 0;
	}
	else if (user_flags & (1 << 1))
	{
		controller_index = 1;
	}
	else if (user_flags & (1 << 2))
	{
		controller_index = 2;
	}
	else if (user_flags & (1 << 3))
	{
		controller_index = 3;
	}
	else
	{
		controller_index = 0;
	}

	/* The three tabs and their lists. */
	strangers_messages_deleted = false;
	// one is the bit that each list below shifts by its controller. Here it only stands for true.
	long one = 1;
	friends_list_reset(one != 0);
	friends_lists_create(controller_index);
	{
		c_y_menu_friends_screen *tab = &friends;
		long controller = controller_index;
		tab->controller_index = controller;
		c_y_menu_friends_list *list = &tab->list;
		list->controller_index = controller;
		list->user_flags = (word)(one << list->controller_index);
	}
	{
		c_y_menu_clan_screen *tab = &clan;
		long controller = controller_index;
		tab->controller_index = controller;
		c_y_menu_clan_list *list = &tab->list;
		list->controller_index = controller;
		list->user_flags = (word)(one << list->controller_index);
	}
	{
		c_y_menu_recent_players_screen *tab = &recent_players;
		long controller = controller_index;
		tab->controller_index = controller;
		c_y_menu_recent_players_list *list = &tab->list;
		list->controller_index = controller;
		list->user_flags = (word)(one << list->controller_index);
	}

	/* The unused store to parameters matches the original's code. The table below then sets parameters
	   to the friends list, which gets the initial focus at the end. */
	*(void *volatile *)&parameters = (void *)ui_definition_get_screen_tag(screen_id);
	{
		s_screen_layout layout =
		{
			&tab_bar,
			k_y_menu_tab_count,
			{
				{ 0, 0, (c_ui_item_list *)(parameters = &friends.list), 0 },
				{ 0, 0, &clan.list, 0 },
				{ 0, 0, &recent_players.list, 0 }
			}
		};

		tab_bar.add_child(&friends);
		tab_bar.add_child(&clan);
		tab_bar.add_child(&recent_players);
		build(&layout);
	}

	/* The user and the messages. */
	{
		s_menu_user_words user;

		player_slot_get_online_user(controller_index, user.data);
		window_manager_set_menu_user(&user);
	}
	message_count = k_maximum_messages;
	online_messages_enumerate(controller_index, messages, &message_count);
	((s_player_slot_view *)&g_player_slots[controller_index])->has_new_messages = false;
	c_ui_widget::initialize();
	friends.focus_first_child((c_ui_widget *)parameters);
}
