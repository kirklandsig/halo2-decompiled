/* ONLINE_Y_MENU.H: the online Y menu (vtable 0x458e58), the screen a
   press of Y opens on Xbox Live: three tabs (the friends, the players met and
   the recent players), each a screen with one list, and the user's pending
   online messages. The lists live in the screen_online_y_menu_*_list.cpp
   files. */

#ifndef ONLINE_Y_MENU_H
#define ONLINE_Y_MENU_H

#include "base_definitions.h"
#include "screen_widgets.h"
#include "online_message_entries.h"

/* the item sources of the friends and players lists are
   g_online_player_data.field_4_4 and .field_8_2 */
#include "friends_and_clan_lists.h"

/* set while a friends or players list exists outside the main menu */
extern bool g_texture_cache_shared_data_preferred;

/* the base of the friends and players lists (vtable 0x45b440; its slots 18,
   19, 20 and 22 are pure in retail) */
class c_y_menu_list : public c_list_widget_with_items
{
public:
	c_y_menu_list(word user_flags);
	~c_y_menu_list();

	virtual void *get_item_data() = 0;
	virtual long get_item_count() = 0;
	virtual void v20(c_ui_widget *item, long index) = 0;
	virtual void *get_items(long *count) = 0;

	long controller_index;
};

/* the friends list (vtable 0x45b3e0), and the players list (vtable 0x45b510)
   with the same layout */
class c_y_menu_friends_list : public c_y_menu_list
{
public:
	c_y_menu_friends_list(word user_flags);

	virtual void v1();
	virtual void v3();
	virtual void v20(c_ui_widget *item, long index);
	virtual void *get_item_data();
	virtual long get_item_count();
	virtual void *get_items(long *count);

	void handle_item(s_controller_reference **controller, long *item);

	/* the gamertag typed into the virtual keyboard */
	word name[0x10];
	c_ui_list_entry items[8];
	long item_count;
	/* filled in by the friends options screen */
	byte entries[100][0xc];
	c_list_item_handler handler;
};

class c_y_menu_players_list : public c_y_menu_list
{
public:
	c_y_menu_players_list(word user_flags);

	virtual void v1();
	virtual void v3();
	virtual void v20(c_ui_widget *item, long index);
	/* folded with c_y_menu_friends_list's (online_y_menu_lists.cpp) */
	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return 8; }
	/* slot 22 is the friends list's too (folded in retail) */
	virtual void *get_items(long *count);

	void handle_item(s_controller_reference **controller, long *item);

	word name[0x10];
	c_ui_list_entry items[8];
	long item_count;
	byte entries[100][0xc];
	c_list_item_handler handler;
};

/* a recent player (0x58 bytes, copied from the player configuration cache):
   its XUID (the id, then its flags) and gamertag */
struct s_recent_player
{
	dword xuid[2];
	union
	{
		/* the player configuration cache reads these as bytes */
		byte cached_profile[0x58 - 0x08];
		struct
		{
			dword xuid_flags;
			word name[16];
			byte unknown2c[0x56 - 0x2c];
			/* the value the player's list item takes its range for
			   (widget_item_set_value_range) */
			signed char range_value;
			byte unknown57;
		};
	};
};
typedef char assert_recent_player_size[(sizeof(s_recent_player) == 0x58) ? 1 : -1];

/* the recent players list (vtable 0x45b4a0) */
class c_y_menu_recent_players_list : public c_ui_item_list
{
public:
	c_y_menu_recent_players_list(word user_flags);
	virtual void v20(c_ui_widget *item, long index);

	/* folded with c_actions_list's (settings_and_options_screens.cpp) */
	virtual void *get_item_data() { return items; }
	/* folded with c_y_menu_friends_list's (online_y_menu_lists.cpp) */
	virtual long get_item_count() { return 8; }

	void handle_item(s_controller_reference **controller, long *item);

	long controller_index;
	c_ui_list_entry items[8];
	c_list_item_handler handler;
};

/* the base of the three tabs (vtable 0x458d78; its slots 18 and 26 are pure in
   retail) */
class c_y_menu_tab_screen : public c_ui_screen
{
public:
	c_y_menu_tab_screen(long a, long b, word user_flags);

	/* shows the user: gamertag, status and voice */
	virtual void v3();
	/* pure in retail's table; each tab lays out its children (0x2312b4) */
	virtual void v18(void *parameters) = 0;
	virtual screen_load_proc get_load_proc() = 0;

	bool shows_online_status;
	s_text_256 text;
};

/* the create function of the screens that cannot be created (menu_screens.cpp) */
c_ui_screen *__stdcall screen_load_none(s_screen_parameters *parameters);

/* the friends tab (vtable 0x458c98) */
class c_y_menu_friends_screen : public c_y_menu_tab_screen
{
public:
	c_y_menu_friends_screen(long a, long b, word user_flags);

	virtual bool v10(s_widget_event *event);
	virtual void v18(void *parameters);
	/* the tabs cannot be created on their own (0x232d48, folded onto the postgame
	   tab's in postgame_statistics.cpp) */
	virtual screen_load_proc get_load_proc() { return screen_load_none; }

	long controller_index;
	c_y_menu_friends_list list;
};

/* the players tab (vtable 0x458ec8) */
class c_y_menu_players_screen : public c_y_menu_tab_screen
{
public:
	c_y_menu_players_screen(long a, long b, word user_flags);

	virtual bool v10(s_widget_event *event);
	/* folded with the friends tab's (online_y_menu_screen.cpp) */
	virtual void v18(void *parameters) { c_ui_widget::v1(); }
	/* the tabs cannot be created on their own (0x232d48, folded onto the postgame
	   tab's in postgame_statistics.cpp) */
	virtual screen_load_proc get_load_proc() { return screen_load_none; }

	long controller_index;
	c_y_menu_players_list list;
};

/* the recent players tab (vtable 0x458f38) */
class c_y_menu_recent_players_screen : public c_y_menu_tab_screen
{
public:
	c_y_menu_recent_players_screen(long a, long b, word user_flags);

	virtual bool v10(s_widget_event *event);
	/* folded with the friends tab's (online_y_menu_screen.cpp) */
	virtual void v18(void *parameters) { c_ui_widget::v1(); }
	/* the tabs cannot be created on their own (0x232d48, folded onto the postgame
	   tab's in postgame_statistics.cpp) */
	virtual screen_load_proc get_load_proc() { return screen_load_none; }

	long controller_index;
	c_y_menu_recent_players_list list;
};

/* the tab bar (vtable 0x45b570): slot 1 remembers its first child */
class c_y_menu_tab_bar : public c_ui_widget
{
public:
	c_y_menu_tab_bar(word user_flags);

	virtual c_ui_text_base *widget_get_text_buffer() { return 0; }
	virtual void v1();
	virtual bool v10(s_widget_event *event);

	c_ui_widget *focused;
};

/* the online Y menu (vtable 0x458e58) */
class c_online_y_menu_screen : public c_ui_screen
{
public:
	c_online_y_menu_screen(long a, long b, word user_flags);
	~c_online_y_menu_screen();

	virtual void v2();
	virtual void v3();
	virtual void v17();
	virtual void v18(void *parameters);
	virtual screen_load_proc get_load_proc();

	/* whether the tab is the one that shows (out of line: y_menu_friends_list_is_current,
	   y_menu_players_list_is_current and y_menu_recent_players_list_is_current) */
	bool tab_is_current(c_ui_screen *tab)
	{
		return tab && tab == tab_bar.focused;
	}

	long controller_index;
	c_y_menu_tab_bar tab_bar;
	c_y_menu_friends_screen friends;
	c_y_menu_players_screen players;
	c_y_menu_recent_players_screen recent_players;
	byte unknown3664[4];
	/* the user's pending online messages */
	s_entry messages[0x7d];
	long message_count;
	bool strangers_messages_deleted;
};

#endif
