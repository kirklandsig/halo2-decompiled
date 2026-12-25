// @flags /O1 /arch:SSE /Gr
/* The online Y menu and its three tabs: the friends, the members of the user's clan and the recent players.
   The menu also keeps the user's pending online messages for the lists of the tabs. */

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
#include "ui_widgets.h"

#pragma intrinsic(memcpy)


static inline void widget_set_user_flags(c_ui_widget *widget, word user_flags)
{
	widget->user_flags = user_flags;
}

/* The part of a player slot that tells that the user's messages have changed. */
struct s_player_slot_messages_view
{
	byte unknown000[0x46d];
	bool messages_changed;
};
CHECK_OFFSET(s_player_slot_messages_view, messages_changed, 0x46d);

#if !GAME_BUILD // a field of the window manager in the whole game (globals.h)
extern char g_window_manager_shell_mode;
#endif

/* The ids of the menu's screen definition, which its tabs use too. */
enum
{
	k_online_y_menu_screen_id_in_main_menu = 0x1a,
	k_online_y_menu_screen_id_in_game = 0x1c
};

/* The icons at the head of a tab, and the frames that they show. */
enum
{
	_tab_image_4 = 4,
	_tab_image_voice = 5,
	_tab_image_online = 6,

	_tab_voice_frame_off = 3,
	_tab_voice_frame_on = 4,
	_tab_voice_frame_speakers = 5,
	_tab_online_frame = 0
};

/* s_y_menu_profile_view::voice_state */
enum
{
	_profile_voice_through_speakers = 1,
	_profile_voice_off = 3
};

// @retail 0x23148e abstract
c_y_menu_tab_screen::c_y_menu_tab_screen(long channel, long window_slot, word user_flags) :
	c_ui_screen(g_window_manager_shell_mode == _shell_mode_main_menu ? k_online_y_menu_screen_id_in_main_menu : k_online_y_menu_screen_id_in_game, channel, window_slot, user_flags),
	shows_clan_rank(false)
{
}

/* A user's profile, as the tabs read it. voice_state is where the user hears voices. */
struct s_y_menu_profile_view
{
	byte unknown000[0x14c];
	long voice_state;
	bool appear_offline;
	byte unknown151[0x1e0 - 0x151];
};
CHECK_SIZE(s_y_menu_profile_view, 0x1e0);
CHECK_OFFSET(s_y_menu_profile_view, voice_state, 0x14c);

/* What the session knows of a user; second_name is the name of the user's clan. */
struct s_y_menu_record_view
{
	wchar_t gamertag[0x20];
	dword appearance[4];
	word second_name[0x10];
	byte unknown70[0x7f - 0x70];
	char highest_level;
	byte unknown80[0x90 - 0x80];
};
CHECK_SIZE(s_y_menu_record_view, 0x90);
CHECK_OFFSET(s_y_menu_record_view, second_name, 0x50);

/* A user's entry in the clan; state is the rank (clan_rank_get_name). */
struct s_y_menu_status_view
{
	byte unknown00[0x1c];
	long state;
	byte unknown20[0x92 - 0x20];
};
/* The data has 0x92 bytes; the long pads it to 0x94. */
CHECK_SIZE(s_y_menu_status_view, 0x94);

struct s_player_profile;
struct s_profile_record;
struct s_player_clan_roster_entry;

/* Shows the user's gamertag with the rank in the clan (on the clan members tab) or the clan's name, and two
   icons: whether the user appears online, and how the user hears voices. Unless voices come through the
   speakers, the second one shows only while the user can talk. */
// @retail 0x2314ce
void c_y_menu_tab_screen::update_tree()
{
	c_ui_widget *voice_bitmap;
	c_ui_widget *online_bitmap;
	c_ui_widget *image_4;
	s_y_menu_profile_view profile;
	long profile_index;
	s_y_menu_record_view record;
	s_y_menu_status_view status;
	word state[0x100];
	word format[0x100];

	c_ui_widget::update_tree();
	voice_bitmap = find_child(_ui_widget_image, _tab_image_voice, false);
	online_bitmap = find_child(_ui_widget_image, _tab_image_online, false);
	image_4 = find_child(_ui_widget_image, _tab_image_4, false);
	s_widget_item item;

	player_slot_get_profile(get_controller_index(), (s_player_profile *)&profile, &profile_index);
	player_slot_get_session_record(get_controller_index(), NULL, (s_profile_record *)&record);
	widget_item_set_value_range(record.highest_level, &item);
	memcpy(item.appearance, record.appearance, sizeof(item.appearance));
	item.flags |= k_widget_item_has_appearance_flag;
	if (shows_clan_rank && player_slot_get_clan_roster_entry(get_controller_index(), (s_player_clan_roster_entry *)&status))
	{
		state[0] = 0;
		format[0] = 0;
		clan_rank_get_name(status.state, state);
		ui_definition_get_string(_player_text_name_and_clan_rank, format);
		unicode_string_format(text.text, format, record.gamertag, state);
	}
	else if (record.second_name[0])
	{
		format[0] = 0;
		ui_definition_get_string(_player_text_name_and_clan, format);
		unicode_string_format(text.text, format, record.gamertag, record.second_name);
	}
	else
	{
		name_buffer_set((s_name_buffer *)text.text, record.gamertag);
	}
	item.flags |= k_widget_item_has_text_flag;
	item.display_text = (long)text.text;
	widget_populate_item_groups(&item, this, 1);
	if (voice_bitmap)
	{
		if (profile.voice_state == _profile_voice_through_speakers)
		{
			voice_bitmap->is_visible = true;
			bitmap_widget_set_frame((s_picture_widget_view *)voice_bitmap, _tab_voice_frame_speakers);
		}
		else if (voice_port_can_talk(get_controller_index()))
		{
			voice_bitmap->is_visible = true;
			if (profile.voice_state == _profile_voice_off)
			{
				bitmap_widget_set_frame((s_picture_widget_view *)voice_bitmap, _tab_voice_frame_off);
			}
			else
			{
				bitmap_widget_set_frame((s_picture_widget_view *)voice_bitmap, _tab_voice_frame_on);
			}
		}
		else
		{
			voice_bitmap->is_visible = false;
		}
	}
	if (image_4)
	{
		image_4->is_visible = false;
	}
	if (online_bitmap)
	{
		if (profile.appear_offline)
		{
			online_bitmap->is_visible = false;
		}
		else
		{
			bitmap_widget_set_frame((s_picture_widget_view *)online_bitmap, _tab_online_frame);
			online_bitmap->is_visible = true;
		}
	}
}

/* The tabs only lay out their children. The original has this one function for all three. */
// @retail 0x2312b4
void c_y_menu_friends_screen::load(void *parameters)
{
	c_ui_widget::initialize();
}

// @retail 0x23169c
c_y_menu_friends_screen::c_y_menu_friends_screen(long channel, long window_slot, word user_flags) :
	c_y_menu_tab_screen(channel, window_slot, user_flags),
	controller_index(NONE),
	list(user_flags)
{
}

/* The original has the same destructors for the friends tab and the clan members tab. */
// @retail 0x2318a0 deleting c_y_menu_friends_screen
// @retail 0x2318bc destructor c_y_menu_friends_screen
// @retail 0x2316d0 destructor c_y_menu_friends_list

/* X (button 2) opens the friends options, which fill the entries of the list; B (1), Y (3) and back (0xd)
   close the menu. */
// @retail 0x231703
bool c_y_menu_friends_screen::handle_event(s_widget_event *event)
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

			parameters.field_c = 0;
			screen_parameters_initialize((s_screen_parameters *)&parameters, 0, 0, 1 << event->controller_index, _window_channel_3, k_window_channel_shared_window, (long)friends_options_screen_load);
			screen = (c_friends_options_screen *)parameters.load(&parameters);
			if (screen)
			{
				list.name[0] = 0;
				screen->list.name = list.name;
				screen->list.entries = list.entries;
				screen->list.entry_count = 100;
				screen->list.source = list.data;
			}
			return true;
		}
		}
	}
	return c_ui_screen::handle_event(event);
}

/* This tab shows the user's rank in the clan. */
// @retail 0x231865
c_y_menu_clan_screen::c_y_menu_clan_screen(long channel, long window_slot, word user_flags) :
	c_y_menu_tab_screen(channel, window_slot, user_flags),
	controller_index(NONE),
	list(user_flags)
{
	shows_clan_rank = true;
}

/* X opens the clan options when the user has a clan, and else only plays a sound. B, Y and back close the
   menu. */
// @retail 0x2318d1
bool c_y_menu_clan_screen::handle_event(s_widget_event *event)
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
			s_local_clan_info request;

			if (local_clan_get(&request))
			{
				s_screen_parameters parameters;
				c_clan_options_screen *screen;

				parameters.field_c = 0;
				screen_parameters_initialize((s_screen_parameters *)&parameters, 0, 0, 1 << event->controller_index, _window_channel_3, k_window_channel_shared_window, (long)clan_options_screen_load);
				screen = (c_clan_options_screen *)parameters.load(&parameters);
				if (screen)
				{
					list.name[0] = 0;
					screen->list.name = list.name;
					screen->list.entries = list.entries;
					screen->list.entry_count = 100;
					screen->list.source = list.data;
				}
			}
			else
			{
				ui_play_sound(2);
			}
			return true;
		}
		}
	}
	return c_ui_screen::handle_event(event);
}

// @retail 0x23179c
c_y_menu_recent_players_screen::c_y_menu_recent_players_screen(long channel, long window_slot, word user_flags) :
	c_y_menu_tab_screen(channel, window_slot, user_flags),
	controller_index(NONE),
	list(user_flags)
{
}

// @retail 0x2317d2 deleting c_y_menu_recent_players_screen
// @retail 0x231826 destructor c_y_menu_recent_players_screen
// @retail 0x2317f0 destructor c_y_menu_recent_players_list

/* B (button 1), Y (3) and back (0xd) close the menu. */
// @retail 0x23183b
bool c_y_menu_recent_players_screen::handle_event(s_widget_event *event)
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
	return c_ui_screen::handle_event(event);
}

// @retail 0x231995
c_ui_screen *__stdcall online_y_menu_open(s_screen_parameters *parameters)
{
	c_online_y_menu_screen *screen = new c_online_y_menu_screen(parameters->channel, parameters->window_slot, parameters->user_flags);

	if (screen)
	{
		screen->is_heap_allocated = true;
		screen->screen_queue_in_window(parameters);
	}
	return screen;
}

/* In voice mail mode the menu supplies its own voice pool until the screen is destroyed. */
// @retail 0x2319d6
c_online_y_menu_screen::c_online_y_menu_screen(long channel, long window_slot, word user_flags) :
	c_ui_screen(g_window_manager_shell_mode == _shell_mode_main_menu ? k_online_y_menu_screen_id_in_main_menu : k_online_y_menu_screen_id_in_game, channel, window_slot, user_flags),
	controller_index(NONE),
	tab_bar(user_flags),
	friends(channel, window_slot, user_flags),
	clan(channel, window_slot, user_flags),
	recent_players(channel, window_slot, user_flags),
	message_count(0)
{
	voice_initialize_menu_pool();
}

// @retail 0x231a7b
c_online_y_menu_screen::~c_online_y_menu_screen()
{
	voice_dispose_menu_pool();
}

// @retail 0x231a5d deleting c_online_y_menu_screen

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

/* Deletes the plain messages (flag 0x10000) from players who are neither friends nor members of the user's
   clan. */
// @retail 0x231ca0
void online_y_menu_delete_strangers_messages(s_online_message_entry *messages, long count, c_online_y_menu_screen *screen)
{
	for (; count; count--, messages++)
	{
		XUID const *xuid = 0;
		if (messages)
			xuid = (XUID const *)&messages->sender_xuid_low;

		if ((messages->flags & 0x10000) && !friends_list_contains(xuid) && !clan_members_list_contains(xuid))
		{
			online_message_delete(screen->controller_index, messages->message_id, false);
		}
	}
}

/* Refreshes the lists and messages. The tab icon uses frame 0 for friends, 1 for clan members and
   2 for recent clan. Once both lists are ready, the menu makes one pass to delete plain messages
   from strangers. A user without a clan needs only the friends list. */
// @retail 0x231cea
void c_online_y_menu_screen::update_tree()
{
	c_ui_widget *current = tab_bar.focused;

	friends_lists_update();
	message_count = 0x7d;
	online_messages_enumerate(controller_index, messages, &message_count);
	if (!strangers_messages_deleted && friends_list_is_ready() && clan_members_list_is_ready())
	{
		online_y_menu_delete_strangers_messages(messages, message_count, this);
		strangers_messages_deleted = true;
	}
	if (current)
	{
		c_ui_widget *bitmap = current->find_child(_ui_widget_image, 1, false);

		if (bitmap)
		{
			short index;

			if (tab_is_current(&friends))
			{
				index = 0;
			}
			else if (tab_is_current(&clan))
			{
				index = 1;
			}
			else if (tab_is_current(&recent_players))
			{
				index = 2;
			}
			else
			{
				goto done;
			}
			bitmap_widget_set_frame((s_picture_widget_view *)bitmap, index);
		}
	}
done:
	c_ui_widget::update_tree();
}

/* Uses the first controller in the user flags, defaulting to controller 0. Sets up all three tabs
   for that user, reads their messages and gives the friends list initial focus. */
// @retail 0x231ae9
void c_online_y_menu_screen::load(void *parameters)
{
	word user_flags = ((s_screen_parameters *)parameters)->user_flags;

	if (user_flags & 1)
	{
		controller_index = 0;
	}
	else if (user_flags & 2)
	{
		controller_index = 1;
	}
	else if (user_flags & 4)
	{
		controller_index = 2;
	}
	else if (user_flags & 8)
	{
		controller_index = 3;
	}
	else
	{
		controller_index = 0;
	}
	strangers_messages_deleted = false;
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
	/* The unused store to parameters matches the original's code. */
	*(void *volatile *)&parameters = (void *)ui_definition_get_screen_tag(screen_id);
	{
		s_screen_layout layout =
		{
			&tab_bar,
			3,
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
	{
		s_window_manager_e94 user;

		player_slot_get_online_user(controller_index, user.data);
		window_manager_set_menu_user(&user);
	}
	message_count = 0x7d;
	online_messages_enumerate(controller_index, messages, &message_count);
	((s_player_slot_messages_view *)&g_player_slots[controller_index])->messages_changed = false;
	c_ui_widget::initialize();
	friends.focus_first_child((c_ui_widget *)parameters);
}
