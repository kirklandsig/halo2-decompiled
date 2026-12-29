// @flags /O1 /Oi /Gr
/* Builds the online Y menu's friends and recent players lists and handles selections on both.
   Start with c_y_menu_friends_list::initialize for the shared friends records. The clan members
   list shares the same base class. The c_y_menu_recent_players_list constructor copies players
   from the player configuration cache, newest first. Each list's handle_item opens the selected
   player's message or actions. online_y_menu_recent_players_item.cpp fills the recent players' rows
   and calls friend_get_flags here to look up a player on the friends list. */

#include "transport_and_bandwidth.h"
#include "recent_player_records.h"
#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include <stddef.h>
#include <string.h>
#include "data_array.h"
#include "globals.h"
#include "screen_widgets.h"
#include "ui_widget_base.h"
#include "online_y_menu.h"
#include "settings_and_options_screens.h"
#include "friends_and_clan_lists.h"
#include "online_friends.h"
#include "online_y_menu_lists.h"
#include "screen_parameters.h"
#include "screen_text_entry.h"
#include "session_local_users.h"
#include "online_y_menu_selected_player.h"
#include "unicode_strings.h"
#include "online_tasks.h"
#include "ui_widgets.h"
#include "online_y_menu_player_row.h"
#include "window_manager.h"
#include "window_channels.h"
#include "record_pool.h"
#include "list_widget_navigation.h"
#include "map_types.h"
#include "recent_players_cache.h"

enum
{
	k_recent_players_list_length = 100,
	k_no_screen_open_flags = 0
};

// Creates the friends list, still without records, and registers what happens when the user selects a row.
// @retail 0x2b2d9a
c_y_menu_friends_list::c_y_menu_friends_list(word user_flags) :
	c_y_menu_list(user_flags),
	item_count(NONE),
	handler(this, (list_item_method)&c_y_menu_friends_list::handle_item)
{
	delegate_register(&item_handlers, &handler);
}

/* Initializes the base of a friends or clan list with no controller assigned.
   Outside the main menu, asks the texture cache to prefer shared data. */
// @retail 0x2b2e6b abstract
c_y_menu_list::c_y_menu_list(word user_flags) :
	c_list_widget_with_items(user_flags),
	controller_index(NONE)
{
	if (g_scenario && g_scenario->type != _map_type_main_menu)
	{
		g_texture_cache_shared_data_preferred = true;
	}
}

/* Clears the texture cache's preference for shared data, even if the other list still exists. */
// @retail 0x2b2ebd
c_y_menu_list::~c_y_menu_list()
{
	g_texture_cache_shared_data_preferred = false;
}

// @retail 0x2b2e9f deleting c_y_menu_list

/* Destroys the friends list and frees its storage when requested.
   The original uses this deleting destructor for both the friends and clan members lists. */
// @retail 0x2b2dfd deleting c_y_menu_friends_list

// Initializes the menu's friends list with the user's shared friend records. The list does not own them.
// @retail 0x2b2e19
void c_y_menu_friends_list::initialize()
{
	data = g_online_player_data.friends_list;
	item_count = NONE;
	owns_record_pool = 0;
	// The base calls and list navigation use the c_widget view of the same list.
	((c_widget *)this)->c_widget::initialize();
}

// Updates the friends list and reassigns its rows when the number of friends changes.
// @retail 0x2b2e31
void c_y_menu_friends_list::update_tree()
{
	data = g_online_player_data.friends_list;
	if (g_online_player_data.friends_list)
	{
		if (item_count != g_online_player_data.friends_list->actual_count)
		{
			item_count = g_online_player_data.friends_list->actual_count;
			list_assign_initial_records((c_widget *)this);
		}
	}
	else
	{
		item_count = NONE;
	}
	((c_widget *)this)->c_widget::update_tree();
}

// Returns the reusable row widgets of the friends tab.
// @retail 0x2b3ef5
void *c_y_menu_friends_list::get_item_data()
{
	return items;
}

// Returns the number of row widgets, including empty rows.
// @retail 0x2b2d7d
long c_y_menu_friends_list::get_item_count()
{
	return NUMBEROF(items);
}

/* Gets the user's pending online messages, which the menu three levels up holds. */
// @retail 0x2b419f
void *c_y_menu_friends_list::get_companion_entries(long *count)
{
	c_online_y_menu_screen *screen = (c_online_y_menu_screen *)parent->parent->parent;

	*count = screen->message_count;
	return screen->messages;
}

/* Opens a message from the selected friend or, if none qualifies, the friend's actions.
   y_menu_select_friend makes that choice. The friends tab skips clan invitations.
   The empty row asks for a gamertag for a new friend request. */
// @retail 0x2b386f
void c_y_menu_friends_list::handle_item(s_widget_event_header **controller, long *datum_index)
{
	s_friend *entry = data ? (s_friend *)record_pool_lookup(data, *datum_index) : 0;

	if (entry)
	{
		if (entry->xuid.qwUserID == 0)
		{
			window_manager_set_target_player(0, _target_player_clan_forget);
			name[0] = 0;
			virtual_keyboard_open((*controller)->controller_index, _virtual_keyboard_friend_gamertag, name,
				XONLINE_GAMERTAG_SIZE);
		}
		else
		{
			s_target_player_selection selection;
			s_screen_parameters parameters;

			parameters.unused0c = 0;
			selection.type = _target_player_friend;
			friend_get_online_friend(entry, &selection.friend_record);
			window_manager_set_target_player(&selection, _target_player_clan_forget);
			screen_parameters_initialize(&parameters, k_no_screen_open_flags, 0,
				1 << (*controller)->controller_index, _window_channel_submenu, k_window_channel_shared_window,
				(long)y_menu_select_friend);
			parameters.load(&parameters);
		}
	}
}

/* Fills in a friend's item, only while the friends tab shows. */
// @retail 0x2b37fd
void c_y_menu_friends_list::bind_item_row(c_ui_widget *item, long unused)
{
	if ((byte)y_menu_friends_list_is_current((c_online_y_menu_screen *)parent->parent->parent))
	{
		long index = online_is_logged_on() ? widget_as_list_row(item)->datum_index : NONE;
		s_friend *entry = data ? (s_friend *)record_pool_lookup(data, index) : 0;
		if (entry)
		{
			bool is_add_friend_row = true;
			if (entry->xuid.qwUserID != 0)
			{
				is_add_friend_row = false;
			}
			y_menu_fill_player_row(this, true, is_add_friend_row, item, entry);
		}
		else
		{
			widget_populate_item_groups(0, item, 0);
		}
	}
}

/* Returns a pointer to the selected player's account ID, or null for a typed gamertag or no selection.
   User and friend records both start with the ID, so the two cases give the same address. */
static __forceinline unsigned __int64 *online_selection_get_account_id(s_target_player_selection *selection)
{
	unsigned __int64 *account_id = 0;

	switch (selection->type)
	{
	case _target_player_user:
		account_id = &selection->xuid.qwUserID;
		break;
	case _target_player_friend:
		account_id = &selection->xuid.qwUserID;
		break;
	}
	return account_id;
}

/* Fills the list's data with players of the player configuration cache, the one met last first. */
// @retail 0x2b393c
c_y_menu_recent_players_list::c_y_menu_recent_players_list(word user_flags) :
	c_ui_item_list(user_flags),
	controller_index(NONE),
	handler(this, (list_item_method)&c_y_menu_recent_players_list::handle_item)
{
	s_recent_player player;
	long iterator;
	long player_index;

	data = user_interface_data_new("recent players list", k_recent_players_list_length, sizeof(s_recent_player_datum));
	record_pool_activate(data);
	iterator = g_recent_players_file.newest_met_index;
	for (player_index = 0; player_index < k_recent_players_list_length &&
		player_configuration_cache_next_recent_player(&player, &iterator); player_index++)
	{
		((s_recent_player_datum *)data->data)[record_pool_allocate(data) & k_record_pool_index_mask].player = player;
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2b3a0a deleting c_y_menu_recent_players_list

/* Fills in the request that selects a recent player as a user: the account ID and flags, and the cached name as an
   ASCII gamertag. */
// @retail 0x2b3e26
void recent_player_get_name_request(s_recent_player const *player, s_player_name_request *request)
{
	memset(request, 0, sizeof(*request));
	memcpy(request->id, &player->identity, sizeof(request->id));
	unicode_string_to_ascii(player->name, request->gamertag, XONLINE_GAMERTAG_SIZE);
	request->gamertag[XONLINE_GAMERTAG_SIZE - 1] = 0;
}

/* Selecting a recent player with an account ID opens a pending game invitation or, if none exists, the
   player's actions. The first check rejects a slot only if all bytes from the salt (the slot generation)
   through the account ID are zero. It does not compare the salt with the one in datum_index. The menu
   makes the player its target before the second check, which tests the ID alone. */
// @retail 0x2b3e4d
void c_y_menu_recent_players_list::handle_item(s_widget_event_header **controller, long *datum_index)
{
	if (*datum_index != NONE)
	{
		s_recent_player_datum *datum = &((s_recent_player_datum *)data->data)[*datum_index & k_record_pool_index_mask];
		byte empty_prefix[offsetof(s_recent_player_datum, player.xuid_flags)] = { 0 };

		if (memcmp(datum, empty_prefix, sizeof(empty_prefix)) != 0)
		{
			s_target_player_selection selection;
			s_screen_parameters parameters;
			unsigned __int64 *account_id;

			parameters.unused0c = 0;
			selection.type = _target_player_user;
			recent_player_get_name_request(&datum->player, &selection.player);
			window_manager_set_target_player(&selection, _target_player_clan_forget);
			account_id = online_selection_get_account_id(&selection);
			if (account_id && *account_id)
			{
				screen_parameters_initialize(&parameters, k_no_screen_open_flags, 0,
					1 << (*controller)->controller_index, _window_channel_submenu, k_window_channel_shared_window,
					(long)y_menu_select_recent_player);
				parameters.load(&parameters);
			}
		}
	}
}

// Returns a player's friend flags (e_friend_flag_bit), or zero if the player is outside the friends list.
// Compares account IDs without the guest number.
// @retail 0x2b3a28
dword friend_get_flags(XUID const *xuid)
{
	dword result = 0;

	if (g_online_player_data.friends_list)
	{
		s_list_item_iterator iterator;

		iterator.iterator.index = NONE;
		iterator.iterator.datum_index = NONE;
		iterator.iterator.data = g_online_player_data.friends_list;
		while (list_item_iterator_next(&iterator))
		{
			if (xuid_equal(&((s_friend *)iterator.item)->xuid, xuid, false))
			{
				XONLINE_FRIEND friend_info;
				s_online_friend listed_friend;

				friend_get_online_friend((s_friend const *)iterator.item, &friend_info);
				online_friend_copy(&friend_info, &listed_friend);
				result = listed_friend.flags;
				break;
			}
		}
	}
	return result;
}
