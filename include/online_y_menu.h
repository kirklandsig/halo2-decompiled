/* The online Y menu, the screen a press of Y opens on Xbox Live. It has three tabs (the friends, the
   members of the user's clan and the recent players), each a screen with one list, and it holds the user's
   pending online messages. */

#ifndef ONLINE_Y_MENU_H
#define ONLINE_Y_MENU_H

#include "base_definitions.h"
#include "screen_widgets.h"
#include "online_message_entries.h"
#include "online_messages.h"
#include "menu_screens.h"
#include "layout_checks.h"

/* The friends list shows g_online_player_data.friends_list, the clan list its clan_members_list. */
#include "friends_and_clan_lists.h"

/* Outside the main menu, creating either list sets this texture cache preference. Destroying either
   list clears it. */
extern bool g_texture_cache_shared_data_preferred;

/* The base of the friends and players lists (vtable 0x45b440). */
class c_y_menu_list : public c_list_widget_with_items
{
public:
	c_y_menu_list(word user_flags);
	~c_y_menu_list();

	virtual void *get_item_data() = 0;
	virtual long get_item_count() = 0;
	/* fills in the widgets of one item */
	virtual void bind_item_row(c_ui_widget *item, long index) = 0;
	/* the user's pending online messages and their number */
	virtual void *get_items(long *count) = 0;

	long controller_index;
};

/* The friends list (vtable 0x45b3e0). */
class c_y_menu_friends_list : public c_y_menu_list
{
public:
	c_y_menu_friends_list(word user_flags);

	virtual void initialize();
	virtual void update_tree();
	virtual void bind_item_row(c_ui_widget *item, long index);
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

/* The list of the members of the user's clan (vtable 0x45b510), laid out like the friends list. */
class c_y_menu_clan_list : public c_y_menu_list
{
public:
	c_y_menu_clan_list(word user_flags);

	virtual void initialize();
	virtual void update_tree();
	virtual void bind_item_row(c_ui_widget *item, long index);
	/* Both lists share these three accessors in the original. */
	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return 8; }
	virtual void *get_items(long *count);

	void handle_item(s_controller_reference **controller, long *item);

	/* the gamertag typed into the virtual keyboard */
	word name[0x10];
	c_ui_list_entry items[8];
	long item_count;
	/* filled in by the clan options screen */
	byte entries[100][0xc];
	c_list_item_handler handler;
};

/* A recent player, copied from the player configuration cache: its XUID (the id, then its flags) and
   gamertag. */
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
			/* The row passes the cached level to widget_item_set_value_range. */
			signed char range_value;
			byte unknown57;
		};
	};
};
CHECK_SIZE(s_recent_player, 0x58);

/* The recent players list (vtable 0x45b4a0). */
class c_y_menu_recent_players_list : public c_ui_item_list
{
public:
	c_y_menu_recent_players_list(word user_flags);
	virtual void bind_item_row(c_ui_widget *item, long index);

	/* the original shares the code of c_actions_list here */
	virtual void *get_item_data() { return items; }
	/* the original shares the code of c_y_menu_friends_list here */
	virtual long get_item_count() { return 8; }

	void handle_item(s_controller_reference **controller, long *item);

	long controller_index;
	c_ui_list_entry items[8];
	c_list_item_handler handler;
};

/* The base of the three tabs (vtable 0x458d78). */
class c_y_menu_tab_screen : public c_ui_screen
{
public:
	c_y_menu_tab_screen(long channel, long window_slot, word user_flags);

	/* shows the user: gamertag, clan and voice */
	virtual void update_tree();
	/* lays out the tab's children */
	virtual void load(void *parameters) = 0;
	virtual screen_load_proc get_load_proc() = 0;

	/* When set, the tab prefers the user's clan rank to the clan name if the rank is available. */
	bool shows_clan_rank;
	s_ui_string_buffer text;
};

/* The friends tab (vtable 0x458c98). */
class c_y_menu_friends_screen : public c_y_menu_tab_screen
{
public:
	c_y_menu_friends_screen(long channel, long window_slot, word user_flags);

	virtual bool handle_event(s_widget_event *event);
	virtual void load(void *parameters);
	/* the original shares the code of c_postgame_team_standings_tab here, for all three tabs */
	virtual screen_load_proc get_load_proc() { return screen_load_none; }

	long controller_index;
	c_y_menu_friends_list list;
};

/* The clan members tab (vtable 0x458ec8). */
class c_y_menu_clan_screen : public c_y_menu_tab_screen
{
public:
	c_y_menu_clan_screen(long channel, long window_slot, word user_flags);

	virtual bool handle_event(s_widget_event *event);
	/* the original shares the code of the friends tab here */
	virtual void load(void *parameters) { c_ui_widget::initialize(); }
	virtual screen_load_proc get_load_proc() { return screen_load_none; }

	long controller_index;
	c_y_menu_clan_list list;
};

/* The recent players tab (vtable 0x458f38). */
class c_y_menu_recent_players_screen : public c_y_menu_tab_screen
{
public:
	c_y_menu_recent_players_screen(long channel, long window_slot, word user_flags);

	virtual bool handle_event(s_widget_event *event);
	/* the original shares the code of the friends tab here */
	virtual void load(void *parameters) { c_ui_widget::initialize(); }
	virtual screen_load_proc get_load_proc() { return screen_load_none; }

	long controller_index;
	c_y_menu_recent_players_list list;
};

/* The tab bar (vtable 0x45b570). The tab that shows is its first child until left or right picks another. */
class c_y_menu_tab_bar : public c_ui_widget
{
public:
	c_y_menu_tab_bar(word user_flags);

	virtual c_ui_text_base *widget_get_text_buffer() { return 0; }
	virtual void initialize();
	virtual bool handle_event(s_widget_event *event);

	c_ui_widget *focused;
};

/* The online Y menu (vtable 0x458e58). */
class c_online_y_menu_screen : public c_ui_screen
{
public:
	c_online_y_menu_screen(long channel, long window_slot, word user_flags);
	~c_online_y_menu_screen();

	virtual void dispose();
	virtual void update_tree();
	virtual void before_load();
	virtual void load(void *parameters);
	virtual screen_load_proc get_load_proc();

	/* Tells whether the tab is the one that shows. The lists have functions of their own for it:
	   y_menu_friends_list_is_current, y_menu_clan_list_is_current and
	   y_menu_recent_players_list_is_current. */
	bool tab_is_current(c_ui_screen *tab)
	{
		return tab && tab == tab_bar.focused;
	}

	long controller_index;
	c_y_menu_tab_bar tab_bar;
	c_y_menu_friends_screen friends;
	c_y_menu_clan_screen clan;
	c_y_menu_recent_players_screen recent_players;
	byte unknown3664[4];
	/* the user's pending online messages */
	s_online_message_entry messages[k_maximum_messages];
	long message_count;
	bool strangers_messages_deleted;
};

#endif
