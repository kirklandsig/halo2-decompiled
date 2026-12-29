/* Pressing Y on Xbox Live opens the friends, clan and recent players tabs.
   c_online_y_menu_screen owns the tabs and their lists. The tabs share the user's pending messages.
   Start at c_online_y_menu_screen::load to see how the menu sets up the tabs.
   See c_y_menu_tab_bar::on_event for how the player moves between them.
   The friends and clan lists supply the recipient buffers for outgoing messages. */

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

/* The base of the friends list and the clan list. Both borrow their records from the pools of
   g_online_player_data and do not free them. get_item_data and get_item_count describe row widgets.
   get_companion_entries returns the menu's pending messages, which the rows count. */
class c_y_menu_list : public c_list_widget_with_items
{
public:
	c_y_menu_list(word user_flags);
	~c_y_menu_list();

	virtual void *get_item_data() = 0;
	virtual long get_item_count() = 0;
	/* Update the row only on the current tab. Fill it from its record while signed in.
	   Hide its groups if the user is signed out or the record cannot be found. */
	virtual void bind_item_row(c_ui_widget *item, long unused) = 0;
	/* Return the menu's pending messages and write their number to count. */
	virtual void *get_companion_entries(long *count) = 0;

	long controller_index;
};

/* The list on the friends tab. It assigns records to its rows again when the pool appears or its count
   changes. The add-friend row at the end counts too. Its zero account ID opens the gamertag keyboard. */
class c_y_menu_friends_list : public c_y_menu_list
{
public:
	c_y_menu_friends_list(word user_flags);

	virtual void initialize();
	virtual void update_tree();
	virtual void bind_item_row(c_ui_widget *item, long unused);
	virtual void *get_item_data();
	virtual long get_item_count();
	virtual void *get_companion_entries(long *count);

	/* Open a message from the selected friend or, if none qualifies, the friend's actions.
	   Skip clan invitations. The empty row opens the keyboard for a new friend request. */
	void handle_item(s_widget_event_header **controller, long *datum_index);

	/* the gamertag typed into the virtual keyboard */
	word name[XONLINE_GAMERTAG_SIZE];
	c_ui_list_entry items[k_y_menu_row_count];
	long item_count; /* This is the last count used to assign rows, or NONE initially or without a pool. */
	/* the ids of the friends that a message goes to, filled in by the friends options screen */
	byte recipient_ids[k_message_recipient_limit][sizeof(XUID)];
	c_list_item_handler handler;
};

/* The list on the clan tab. It follows sorted references to the shared roster. Players who invited the user
   come first, even if the user has no clan. The clan's other invitees come last before the empty row. */
class c_y_menu_clan_list : public c_y_menu_list
{
public:
	c_y_menu_clan_list(word user_flags);

	virtual void initialize();
	virtual void update_tree();
	virtual void bind_item_row(c_ui_widget *item, long unused);
	/* Return the row widgets, their count and the menu's pending messages, respectively.
	   The friends and clan lists share these three accessors in the original, whose linker kept
	   one copy of functions with the same code. */
	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void *get_companion_entries(long *count);

	/* Open a message from the selected player or, if none qualifies, the player's actions.
	   Skip friend requests. The empty row offers an invitation with permission, or clan
	   creation for a user without a clan once the slot's clan and member lookups finish. */
	void handle_item(s_widget_event_header **controller, long *reference_index);

	/* the gamertag typed into the virtual keyboard */
	word name[XONLINE_GAMERTAG_SIZE];
	c_ui_list_entry items[k_y_menu_row_count];
	long item_count; /* This is the last count used to assign rows, or NONE initially or without a pool. */
	/* the ids of the members that a message goes to, filled in by the clan options screen */
	byte recipient_ids[k_message_recipient_limit][sizeof(XUID)];
	c_list_item_handler handler;
};

/* The recent players tab copies up to 100 players from the configuration cache, newest first.
   It skips local players, guests and players without a name or online account. */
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

	/* Open messages for a pending game invitation, otherwise the player's actions.
	   A zero account ID opens neither screen. Messages can include more than the invitation. */
	void handle_item(s_widget_event_header **controller, long *datum_index);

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

	/* Refresh the player's name, appearance, level, clan and status indicators. */
	virtual void update_tree();
	/* Initialize the tab's widgets. */
	virtual void load(void *parameters) = 0;
	virtual screen_load_proc get_load_proc() = 0;

	/* If set, show the user's clan rank in place of the clan name whenever the user has a clan ID. */
	bool shows_clan_rank;
	s_ui_string_buffer text; /* The player's name, with the clan's name or the rank if there is one. */
};

/* The friends tab. */
class c_y_menu_friends_screen : public c_y_menu_tab_screen
{
public:
	c_y_menu_friends_screen(long channel, long window_slot, word user_flags);

	/* Return true for X (friends options) and B, Y or Back (close the menu).
	   Friends options borrows the list's records, gamertag buffer and recipient buffer.
	   Pass other events to the base screen. */
	virtual bool on_event(s_widget_event *event);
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

	/* Return true for X (clan options) and B, Y or Back (close the menu).
	   X sounds an error without a cached clan. Clan options borrows the list's records,
	   gamertag buffer and recipient buffer. Pass other events to the base screen. */
	virtual bool on_event(s_widget_event *event);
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
	virtual bool on_event(s_widget_event *event);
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

	virtual c_ui_text_base *widget_get_text() { return 0; }
	virtual void initialize();
	/* Move between tabs and return true if the tab bar or the base widget handles the event.
	   Left and Right skip hidden tabs and wrap at the ends. Both count as handled even if
	   focus stays put. When focus is set, at least one tab must be visible.
	   Forward other events to the base widget. */
	virtual bool on_event(s_widget_event *event);

	c_ui_widget *focused; /* The tab that shows, or NULL before initialization. */
};

/* The menu owns all three tabs and the pending message summaries.
   In voice mail mode, when voice memory serves only recorded messages and not voice chat, it selects
   a memory pool for the voice engine even if allocation fails.
   On success it tries to start the engine. Destruction in that mode stops the engine and frees the pool
   if allocated, then clears the selection. */
class c_online_y_menu_screen : public c_ui_screen
{
public:
	c_online_y_menu_screen(long channel, long window_slot, word user_flags);
	~c_online_y_menu_screen();

	/* Clear the menu user and release the shared lists. */
	virtual void dispose();

	/* Refresh lists and messages. Once the friends list and any cached clan's list are ready,
	   request deletion of plain messages from senders on neither list.
	   Even an empty or failed inbox query uses the one pass per load. */
	virtual void update_tree();

	/* Give each tab a chance to prepare before the menu builds its layout. */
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
	byte unused_before_messages[4]; /* No function reads or writes these bytes. */
	/* the user's pending online messages */
	s_online_message_entry messages[k_maximum_messages];
	long message_count;
	bool strangers_messages_deleted; /* Limit the deletion pass to once per load. */
};
CHECK_OFFSET(c_online_y_menu_screen, tab_bar.focused, 0x684);
CHECK_OFFSET(c_online_y_menu_screen, friends, 0x688);
CHECK_OFFSET(c_online_y_menu_screen, clan, 0x1818);
CHECK_OFFSET(c_online_y_menu_screen, recent_players, 0x29a8);

/* Creating the friends or clan list in a scenario outside the main menu sets this texture cache
   preference. Destroying either list clears it. */
extern bool g_texture_cache_shared_data_preferred;

#endif
