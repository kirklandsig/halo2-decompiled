// @flags /O1 /arch:SSE /Gr
/* ONLINE_Y_MENU_SCREEN.CPP: the online Y menu, its three tabs (the friends,
   the players met and the recent players) and the user's pending online
   messages */

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include <stddef.h>
#include <string.h>
#include "globals.h"
#include "screen_widgets.h"
#include "user_interface_lists.h"
#include "window_channels.h"
#include "online_y_menu.h"

#pragma intrinsic(memcpy)

struct s_message;
void screen_parameters_initialize(s_message *message, word a, dword *id, short b, long c, long d, long e);
void ui_play_sound(long sound);
void window_manager_online_menu_close();
void voice_initialize_menu_pool(void);
void voice_dispose_menu_pool(void);
void window_manager_set_menu_user(s_window_manager_e94 *value);
void friends_list_reset(bool dispose);
struct s_friend_request
{
	byte data[0x6a2];
};
bool friend_request_get(s_friend_request *request);
bool friends_list_contains(XUID const *xuid);
bool players_list_contains(XUID const *xuid);
bool friends_list_task_running();
bool clan_members_list_is_ready();
void friends_lists_update();
void friends_lists_create(long controller_index);
void __stdcall online_messages_enumerate(DWORD controller_index, s_entry *entries, long *count);
void online_message_delete(DWORD controller_index, DWORD message_id, bool block_sender);
long ui_definition_get_screen_tag(long screen_id);
void player_slot_get_online_user(long player, dword *out);
struct s_picture_widget_view;
void bitmap_widget_set_frame(s_picture_widget_view *widget, short index);

static inline void widget_set_user_flags(c_ui_widget *widget, word user_flags)
{
	widget->user_flags = user_flags;
}

/* a user's slot: set when the user's messages changed */
struct s_player_slot_messages_view
{
	byte unknown000[0x46d];
	bool messages_changed;
};
typedef char assert_player_slot_messages_changed[(offsetof(s_player_slot_messages_view, messages_changed) == 0x46d) ? 1 : -1];

#if !GAME_BUILD // a field of the window manager in the whole game (globals.h)
extern char g_window_manager_shell_mode;
#endif

c_ui_screen *__stdcall clan_options_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall friends_options_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall online_y_menu_open(s_screen_parameters *parameters);

/* ---- the tabs ---- */

/* the tabs share the menu's screen kind */
// @retail 0x23148e abstract
c_y_menu_tab_screen::c_y_menu_tab_screen(long a, long b, word user_flags) :
	c_ui_screen(g_window_manager_shell_mode == 2 ? 0x1a : 0x1c, a, b, user_flags),
	shows_online_status(false)
{
}

/* a user's profile, as the tabs read it */
struct s_y_menu_profile_view
{
	byte unknown000[0x14c];
	long voice_state;
	bool voice_muted;
	byte unknown151[0x1e0 - 0x151];
};
typedef char assert_y_menu_profile_view_size[(sizeof(s_y_menu_profile_view) == 0x1e0) ? 1 : -1];
typedef char assert_y_menu_profile_voice_state[(offsetof(s_y_menu_profile_view, voice_state) == 0x14c) ? 1 : -1];

/* a user's record: the gamertag first, a second name at +0x50 */
struct s_y_menu_record_view
{
	wchar_t gamertag[0x20];
	dword appearance[4];
	word second_name[0x10];
	byte unknown70[0x7f - 0x70];
	char highest_level;
	byte unknown80[0x90 - 0x80];
};
typedef char assert_y_menu_record_view_size[(sizeof(s_y_menu_record_view) == 0x90) ? 1 : -1];
typedef char assert_y_menu_record_second_name[(offsetof(s_y_menu_record_view, second_name) == 0x50) ? 1 : -1];

/* a user's online status */
struct s_y_menu_status_view
{
	byte unknown00[0x1c];
	long state;
	byte unknown20[0x92 - 0x20];
};
/* 0x92 bytes of data, padded to 0x94 by the long */
typedef char assert_y_menu_status_view_size[(sizeof(s_y_menu_status_view) == 0x94) ? 1 : -1];

struct s_player_profile;
struct s_profile_record;
struct s_player_slot_blockb82;
struct s_name_buffer;
void player_slot_get_profile(long index, s_player_profile *profile, long *profile_index);
void player_slot_get_session_record(long index, dword *xuid, s_profile_record *record);
bool player_slot_get_online_status(long index, s_player_slot_blockb82 *block);
void clan_rank_get_name(long state, word *buffer);
void ui_definition_get_string(long string_handle, word *buffer);
word *unicode_string_format(word *buffer, const word *format, ...);
void name_buffer_set(s_name_buffer *buffer, const wchar_t *name);
bool voice_port_can_talk(long port);
void widget_item_set_value_range(long value, s_widget_item *item);
void widget_populate_item_groups(s_widget_item *items, c_ui_widget *widget, long count);

/* shows the user: the gamertag with the online status (the players tab)
   or the second name, and the voice and muted icons */
// @retail 0x2314ce
void c_y_menu_tab_screen::v3()
{
	c_ui_widget *voice_bitmap;
	c_ui_widget *muted_bitmap;
	c_ui_widget *bitmap4;
	s_y_menu_profile_view profile;
	long profile_index;
	s_y_menu_record_view record;
	s_y_menu_status_view status;
	word state[0x100];
	word format[0x100];

	c_ui_widget::v3();
	voice_bitmap = find_child(8, 5, false);
	muted_bitmap = find_child(8, 6, false);
	bitmap4 = find_child(8, 4, false);
	s_widget_item item;

	player_slot_get_profile(get_controller_index(), (s_player_profile *)&profile, &profile_index);
	player_slot_get_session_record(get_controller_index(), NULL, (s_profile_record *)&record);
	widget_item_set_value_range(record.highest_level, &item);
	memcpy(item.appearance, record.appearance, sizeof(item.appearance));
	item.flags |= 2;
	if (shows_online_status && player_slot_get_online_status(get_controller_index(), (s_player_slot_blockb82 *)&status))
	{
		state[0] = 0;
		format[0] = 0;
		clan_rank_get_name(status.state, state);
		ui_definition_get_string(0x280006be, format);
		unicode_string_format(text.text, format, record.gamertag, state);
	}
	else if (record.second_name[0])
	{
		format[0] = 0;
		ui_definition_get_string(0x220006bd, format);
		unicode_string_format(text.text, format, record.gamertag, record.second_name);
	}
	else
	{
		name_buffer_set((s_name_buffer *)text.text, record.gamertag);
	}
	item.flags |= 1;
	item.display_text = (long)text.text;
	widget_populate_item_groups(&item, this, 1);
	if (voice_bitmap)
	{
		if (profile.voice_state == 1)
		{
			voice_bitmap->is_visible = true;
			bitmap_widget_set_frame((s_picture_widget_view *)voice_bitmap, 5);
		}
		else if (voice_port_can_talk(get_controller_index()))
		{
			voice_bitmap->is_visible = true;
			if (profile.voice_state == 3)
			{
				bitmap_widget_set_frame((s_picture_widget_view *)voice_bitmap, 3);
			}
			else
			{
				bitmap_widget_set_frame((s_picture_widget_view *)voice_bitmap, 4);
			}
		}
		else
		{
			voice_bitmap->is_visible = false;
		}
	}
	if (bitmap4)
	{
		bitmap4->is_visible = false;
	}
	if (muted_bitmap)
	{
		if (profile.voice_muted)
		{
			muted_bitmap->is_visible = false;
		}
		else
		{
			bitmap_widget_set_frame((s_picture_widget_view *)muted_bitmap, 0);
			muted_bitmap->is_visible = true;
		}
	}
}

/* the tabs only lay out their children (the players and recent players tabs
   declare the same body, which folds onto this one) */
// @retail 0x2312b4
void c_y_menu_friends_screen::v18(void *parameters)
{
	c_ui_widget::v1();
}

/* the friends tab and its list */
// @retail 0x23169c
c_y_menu_friends_screen::c_y_menu_friends_screen(long a, long b, word user_flags) :
	c_y_menu_tab_screen(a, b, user_flags),
	controller_index(NONE),
	list(user_flags)
{
}

/* the players tab's destructors are the friends tab's */
// @retail 0x2318a0 deleting c_y_menu_friends_screen
// @retail 0x2318bc destructor c_y_menu_friends_screen
// @retail 0x2316d0 destructor c_y_menu_friends_list

/* a press of X opens the friends options; back, B and start close the menu */
// @retail 0x231703
bool c_y_menu_friends_screen::v10(s_widget_event *event)
{
	if (event->type == 5)
	{
		switch (event->param)
		{
		case 1:
		case 3:
		case 0xd:
			window_manager_online_menu_close();
			return true;
		case 2:
		{
			s_screen_parameters parameters;
			c_friends_options_screen *screen;

			parameters.field_c = 0;
			screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << event->controller_index, 3, 4, (long)friends_options_screen_load);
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
	return c_ui_screen::v10(event);
}

/* the players tab shows the user's online status */
// @retail 0x231865
c_y_menu_players_screen::c_y_menu_players_screen(long a, long b, word user_flags) :
	c_y_menu_tab_screen(a, b, user_flags),
	controller_index(NONE),
	list(user_flags)
{
	shows_online_status = true;
}

/* a press of X opens the clan options when a friend request is pending */
// @retail 0x2318d1
bool c_y_menu_players_screen::v10(s_widget_event *event)
{
	if (event->type == 5)
	{
		switch (event->param)
		{
		case 1:
		case 3:
		case 0xd:
			window_manager_online_menu_close();
			return true;
		case 2:
		{
			s_friend_request request;

			if (friend_request_get(&request))
			{
				s_screen_parameters parameters;
				c_clan_options_screen *screen;

				parameters.field_c = 0;
				screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << event->controller_index, 3, 4, (long)clan_options_screen_load);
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
	return c_ui_screen::v10(event);
}

/* the recent players tab and its list */
// @retail 0x23179c
c_y_menu_recent_players_screen::c_y_menu_recent_players_screen(long a, long b, word user_flags) :
	c_y_menu_tab_screen(a, b, user_flags),
	controller_index(NONE),
	list(user_flags)
{
}

// @retail 0x2317d2 deleting c_y_menu_recent_players_screen
// @retail 0x231826 destructor c_y_menu_recent_players_screen
// @retail 0x2317f0 destructor c_y_menu_recent_players_list

/* back, B and start close the menu */
// @retail 0x23183b
bool c_y_menu_recent_players_screen::v10(s_widget_event *event)
{
	if (event->type == 5)
	{
		switch (event->param)
		{
		case 1:
		case 3:
		case 0xd:
			window_manager_online_menu_close();
			return true;
		}
	}
	return c_ui_screen::v10(event);
}

/* ---- the menu ---- */

/* loads the online Y menu */
// @retail 0x231995
c_ui_screen *__stdcall online_y_menu_open(s_screen_parameters *parameters)
{
	c_online_y_menu_screen *screen = new c_online_y_menu_screen(parameters->a, parameters->b, parameters->user_flags);

	if (screen)
	{
		screen->is_heap_allocated = true;
		screen->screen_queue_in_window(parameters);
	}
	return screen;
}

/* the menu reserves the voice pool its tabs use */
// @retail 0x2319d6
c_online_y_menu_screen::c_online_y_menu_screen(long a, long b, word user_flags) :
	c_ui_screen(g_window_manager_shell_mode == 2 ? 0x1a : 0x1c, a, b, user_flags),
	controller_index(NONE),
	tab_bar(user_flags),
	friends(a, b, user_flags),
	players(a, b, user_flags),
	recent_players(a, b, user_flags),
	message_count(0)
{
	voice_initialize_menu_pool();
}

/* frees the menu's voice pool */
// @retail 0x231a7b
c_online_y_menu_screen::~c_online_y_menu_screen()
{
	voice_dispose_menu_pool();
}

// @retail 0x231a5d deleting c_online_y_menu_screen

/* the menu's load proc */
// @retail 0x2312bc
screen_load_proc c_online_y_menu_screen::get_load_proc()
{
	return online_y_menu_open;
}

/* closing the menu clears the user and resets the friends list */
// @retail 0x231c8c
void c_online_y_menu_screen::v2()
{
	c_ui_widget::v2();
	window_manager_set_menu_user(0);
	friends_list_reset(true);
}

/* passes slot 17 on to the three tabs */
// @retail 0x231ac4
void c_online_y_menu_screen::v17()
{
	c_ui_screen *tab;

	tab = &friends;
	tab->v17();
	tab = &players;
	tab->v17();
	tab = &recent_players;
	tab->v17();
}

/* deletes the messages from players who are neither friends nor players met
   (once, when the friends list is ready) */
// @retail 0x231ca0
void online_y_menu_delete_strangers_messages(s_entry *messages, long count, c_online_y_menu_screen *screen)
{
	for (; count; count--, messages++)
	{
		XUID const *xuid = 0;
		if (messages)
			xuid = (XUID const *)&messages->sender_xuid_low;

		if ((messages->flags & 0x10000) && !friends_list_contains(xuid) && !players_list_contains(xuid))
		{
			online_message_delete(screen->controller_index, messages->message_id, false);
		}
	}
}

/* the current tab's icon shows which tab it is */
// @retail 0x231cea
void c_online_y_menu_screen::v3()
{
	c_ui_widget *current = tab_bar.focused;

	friends_lists_update();
	message_count = 0x7d;
	online_messages_enumerate(controller_index, messages, &message_count);
	if (!strangers_messages_deleted && friends_list_task_running() && clan_members_list_is_ready())
	{
		online_y_menu_delete_strangers_messages(messages, message_count, this);
		strangers_messages_deleted = true;
	}
	if (current)
	{
		c_ui_widget *bitmap = current->find_child(8, 1, false);

		if (bitmap)
		{
			short index;

			if (tab_is_current(&friends))
			{
				index = 0;
			}
			else if (tab_is_current(&players))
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
	c_ui_widget::v3();
}

/* the user's controller, the tabs and their lists, and the user's messages */
// @retail 0x231ae9
void c_online_y_menu_screen::v18(void *parameters)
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
		c_y_menu_players_screen *tab = &players;
		long controller = controller_index;
		tab->controller_index = controller;
		c_y_menu_players_list *list = &tab->list;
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
	/* Preserve the write before the layout reuses this parameter slot. */
	*(void *volatile *)&parameters = (void *)ui_definition_get_screen_tag(screen_id);
	{
		s_screen_layout layout =
		{
			&tab_bar,
			3,
			{
				{ 0, 0, (c_ui_item_list *)(parameters = &friends.list), 0 },
				{ 0, 0, &players.list, 0 },
				{ 0, 0, &recent_players.list, 0 }
			}
		};

		tab_bar.add_child(&friends);
		tab_bar.add_child(&players);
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
	c_ui_widget::v1();
	friends.v7((c_ui_widget *)parameters);
}
