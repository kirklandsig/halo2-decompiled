/* Pressing Y on Xbox Live opens the friends, clan and recent players tabs. They share the
   signed-in player's pending messages. c_online_y_menu_screen owns the tabs and their lists.
   Start at c_online_y_menu_screen::load for how the menu sets up the three tabs.
   See c_y_menu_tab_bar::handle_event for how the player moves between them.
   The friends and clan lists also supply the recipient buffers for outgoing messages. */

#ifndef ONLINE_Y_MENU_H
#define ONLINE_Y_MENU_H

#include "base_definitions.h"
#include "screen_widgets.h"
#include "online_message_entries.h"
#include "online_messages.h"
#include "menu_screens.h"
#include "recent_player_records.h"
#include "layout_checks.h"
#include "friends_and_clan_lists.h"

enum
{
	k_y_menu_row_count = 8, /* Row widgets reused as the player scrolls. */
	k_message_recipient_limit = 100
};

/* The friends and clan tabs borrow their lists from g_online_player_data. get_item_data
   and get_item_count describe row widgets. get_items returns the menu's pending messages. */
class c_y_menu_list : public c_list_widget_with_items
{
public:
	c_y_menu_list(word user_flags);
	~c_y_menu_list();

	virtual void *get_item_data() = 0;
	virtual long get_item_count() = 0;
	/* Fill the row from its record only on the current tab.
	   Clear the row if its record cannot be found. */
	virtual void bind_item_row(c_ui_widget *item, long unused) = 0;
	/* Return the menu's pending messages and write their number to count. */
	virtual void *get_items(long *count) = 0;

	long controller_index;
};

/* The friends tab reassigns rows when the number of friends changes.
   The s_friend with a zero account ID opens the gamertag keyboard. */
class c_y_menu_friends_list : public c_y_menu_list
{
public:
	c_y_menu_friends_list(word user_flags);

	virtual void initialize();
	virtual void update_tree();
	virtual void bind_item_row(c_ui_widget *item, long unused);
	virtual void *get_item_data();
	virtual long get_item_count();
	virtual void *get_items(long *count);

	/* Open a message from the selected friend or, if none qualifies, the friend's actions.
	   Skip clan invitations. The empty row opens the keyboard for a new friend request. */
	void handle_item(s_controller_reference **controller, long *datum_index);

	/* the gamertag typed into the virtual keyboard */
	word name[XONLINE_GAMERTAG_SIZE];
	c_ui_list_entry items[k_y_menu_row_count];
	long item_count; /* Last pool count used to assign rows, or NONE before the first update. */
	/* the ids of the friends that a message goes to, filled in by the friends options screen */
	byte recipient_ids[k_message_recipient_limit][sizeof(XUID)];
	c_list_item_handler handler;
};

/* The clan tab resolves sorted references to the shared roster. Players who invited the user come
   first, even when the user has no clan. Players the user invited come last among the players. */
class c_y_menu_clan_list : public c_y_menu_list
{
public:
	c_y_menu_clan_list(word user_flags);

	virtual void initialize();
	virtual void update_tree();
	virtual void bind_item_row(c_ui_widget *item, long unused);
	/* Return the row widgets, their count and the menu's pending messages, respectively.
	   The friends and clan lists share these three accessors in the original. */
	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void *get_items(long *count);

	/* Open a message from the selected clan member or, if none qualifies, the member's actions.
	   Skip friend requests. The empty row offers an invitation or clan creation when allowed. */
	void handle_item(s_controller_reference **controller, long *reference_index);

	/* the gamertag typed into the virtual keyboard */
	word name[XONLINE_GAMERTAG_SIZE];
	c_ui_list_entry items[k_y_menu_row_count];
	long item_count; /* Last pool count used to assign rows, or NONE before the first update. */
	/* the ids of the members that a message goes to, filled in by the clan options screen */
	byte recipient_ids[k_message_recipient_limit][sizeof(XUID)];
	c_list_item_handler handler;
};

/* The recent players tab owns a copy of the players from the configuration cache, newest first. */
class c_y_menu_recent_players_list : public c_ui_item_list
{
public:
	c_y_menu_recent_players_list(word user_flags);
	/* Show cached appearance and current session and voice status only while this tab is open. */
	virtual void bind_item_row(c_ui_widget *item, long unused);

	/* Return the reusable row widgets. The original shares this code with c_actions_list. */
	virtual void *get_item_data() { return items; }
	/* Return the number of row widgets, including empty rows.
	   The original shares this code with c_y_menu_friends_list. */
	virtual long get_item_count() { return NUMBEROF(items); }

	/* Open a pending game invitation or, if none exists, the player's actions.
	   A zero account ID opens neither screen. */
	void handle_item(s_controller_reference **controller, long *datum_index);

	long controller_index;
	c_ui_list_entry items[k_y_menu_row_count];
	c_list_item_handler handler;
};

/* Each tab shows the local player above its list. B, Y and Back close the menu on all three.
   The menu sets each tab's controller_index and its list's together when it loads. */
class c_y_menu_tab_screen : public c_ui_screen
{
public:
	c_y_menu_tab_screen(long channel, long window_slot, word user_flags);

	/* Refresh the gamertag, clan and voice indicators. */
	virtual void update_tree();
	/* Initialize the tab's widgets. */
	virtual void load(void *parameters) = 0;
	virtual screen_load_proc get_load_proc() = 0;

	/* When set, the tab prefers the user's clan rank to the clan name if the rank is available. */
	bool shows_clan_rank;
	s_ui_string_buffer text;
};

/* The friends tab. */
class c_y_menu_friends_screen : public c_y_menu_tab_screen
{
public:
	c_y_menu_friends_screen(long channel, long window_slot, word user_flags);

	/* Handle X, B, Y and Back and return true for those buttons.
	   X opens friends options and lends the submenu the recipient buffer.
	   B, Y and Back close the menu. Pass other events to the base screen. */
	virtual bool handle_event(s_widget_event *event);
	virtual void load(void *parameters);
	/* Return screen_load_none, which opens nothing and returns null. The menu creates
	   the tabs itself. The original shares this code with c_postgame_team_standings_tab
	   for all three tabs. */
	virtual screen_load_proc get_load_proc() { return screen_load_none; }

	long controller_index;
	c_y_menu_friends_list list;
};

/* The clan members tab. */
class c_y_menu_clan_screen : public c_y_menu_tab_screen
{
public:
	c_y_menu_clan_screen(long channel, long window_slot, word user_flags);

	/* Handle X, B, Y and Back and return true for those buttons.
	   X opens clan options if the user's clan record is cached and otherwise plays the error sound.
	   B, Y and Back close the menu. Pass other events to the base screen. */
	virtual bool handle_event(s_widget_event *event);
	/* Initialize the tab and its child widgets. The original shares this code with the friends tab. */
	virtual void load(void *parameters) { c_ui_widget::initialize(); }
	virtual screen_load_proc get_load_proc() { return screen_load_none; }

	long controller_index;
	c_y_menu_clan_list list;
};

/* The recent players tab. */
class c_y_menu_recent_players_screen : public c_y_menu_tab_screen
{
public:
	c_y_menu_recent_players_screen(long channel, long window_slot, word user_flags);

	/* Close the menu and return true for B, Y and Back.
	   Pass other events, including X, to the base screen and return its result. */
	virtual bool handle_event(s_widget_event *event);
	/* Initialize the tab and its child widgets. The original shares this code with the friends tab. */
	virtual void load(void *parameters) { c_ui_widget::initialize(); }
	virtual screen_load_proc get_load_proc() { return screen_load_none; }

	long controller_index;
	c_y_menu_recent_players_list list;
};

/* The tab bar. The tab that shows is its first child until left or right picks another. */
class c_y_menu_tab_bar : public c_ui_widget
{
public:
	c_y_menu_tab_bar(word user_flags);

	virtual c_ui_text_base *widget_get_text_buffer() { return 0; }
	virtual void initialize();
	/* Move between tabs and return true if the tab bar or the base widget handles the event.
	   Left and Right skip hidden tabs and wrap at the ends. Both count as handled even if
	   focus stays put. When focus is set, at least one tab must be visible.
	   Forward other events to the base widget. */
	virtual bool handle_event(s_widget_event *event);

	c_ui_widget *focused;
};

/* The menu owns all three tabs and the pending messages. In voice mail mode, it allocates
   a pool of memory for the voice engine when the menu opens and releases it when the menu
   is destroyed. */
class c_online_y_menu_screen : public c_ui_screen
{
public:
	c_online_y_menu_screen(long channel, long window_slot, word user_flags);
	~c_online_y_menu_screen();

	/* Clear the menu user and release the shared lists. */
	virtual void dispose();

	/* Refresh messages and lists. Once both lists are ready, delete plain messages from senders
	   on neither list. Without a cached clan, only the friends list has to be ready. */
	virtual void update_tree();

	/* Prepare each tab before building the menu. */
	virtual void before_load();

	/* Set up the menu and open the friends tab. Use the first controller in user_flags,
	   defaulting to 0. Clear the user's new message indicator. */
	virtual void load(void *parameters);
	virtual screen_load_proc get_load_proc();

	/* Return true if tab is the tab that has focus. The three lists have their own
	   checks in y_menu_friends_list_is_current, y_menu_clan_list_is_current and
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
	bool strangers_messages_deleted; /* Limit the deletion pass to once per load. */
};
CHECK_OFFSET(c_online_y_menu_screen, tab_bar.focused, 0x684);
CHECK_OFFSET(c_online_y_menu_screen, friends, 0x688);
CHECK_OFFSET(c_online_y_menu_screen, clan, 0x1818);
CHECK_OFFSET(c_online_y_menu_screen, recent_players, 0x29a8);

/* Outside the main menu, creating the friends or clan list sets this texture cache preference.
   Destroying either list clears it. */
extern bool g_texture_cache_shared_data_preferred;

#endif
