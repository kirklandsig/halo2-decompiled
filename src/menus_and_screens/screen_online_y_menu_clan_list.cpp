// @flags /O1 /Oi /Gr
/* The list on the clan tab of the online Y menu, and the bar that switches between the menu's tabs.
   An Xbox Live user who is not a guest can request the menu with Y from the main menu or a pause screen.
   The list shows clan members, players who invited the user and players the user invited.
   Start with update_tree for assigning rows, bind_item_row for filling one and handle_item for selecting one.
   The empty row lets the user invite a player or start a clan.
   c_y_menu_tab_bar::on_event moves focus among visible tabs. */

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include "data_array.h"
#include "screen_widgets.h"
#include "dialog_screens.h"
#include "ui_widget_base.h"
#include "player_slot_online_status.h"
#include "player_slots.h"
#include "online_y_menu.h"

#include "screen_parameters.h"
#include "screen_text_entry.h"
#include "ui_drawing_and_resources.h"
#include "friends_and_clan_lists.h"
#include "online_y_menu_selected_player.h"
#include "window_manager.h"
#include "window_channels.h"
#include "record_pool.h"
#include "online_tasks.h"
#include "online_player_status_texts.h"
#include "settings_and_options_screens.h"
#include "ui_widgets.h"
#include "online_y_menu_player_row.h"
#include "list_widget_navigation.h"

enum { k_clan_submenu_open_flags = 0 };

// Registers the handler for selecting a clan row.
// @retail 0x2b3f15
c_y_menu_clan_list::c_y_menu_clan_list(word user_flags) :
	c_y_menu_list(user_flags),
	item_count(NONE),
	handler(this, (list_item_method)&c_y_menu_clan_list::handle_item)
{
	delegate_register(&item_handlers, &handler);
}

/* Initialize the clan list with the shared online roster.
   The list borrows the record pool and leaves its lifetime to the owner. */
// @retail 0x2b3f78
void c_y_menu_clan_list::initialize()
{
	data = g_online_player_data.clan_members_list;
	item_count = NONE;
	owns_record_pool = false;
	// c_widget is a second view of the same object, described in ui_widget_base.h.
	// This call runs c_ui_item_list::initialize.
	((c_widget *)this)->c_widget::initialize();
}

/* Reassign rows when the pool count changes. It includes invitation senders and the empty row. */
// @retail 0x2b3f90
void c_y_menu_clan_list::update_tree()
{
	data = g_online_player_data.clan_members_list;
	if (g_online_player_data.clan_members_list)
	{
		if (item_count != g_online_player_data.clan_members_list->actual_count)
		{
			item_count = g_online_player_data.clan_members_list->actual_count;
			list_assign_initial_records((c_widget *)this);
		}
	}
	else
	{
		item_count = NONE;
	}
	((c_widget *)this)->c_widget::update_tree();
}

// Handle the user's selection of a clan list row.
// For a player it loads y_menu_select_clan_member, which opens a message from that player or, if there is
// none, the menu of actions for the player. The clan list ignores friend requests.
// The empty row offers an invitation or a new clan.
// @retail 0x2b4059
void c_y_menu_clan_list::handle_item(s_widget_event_header **controller, long *reference_index)
{
	if (*reference_index != NONE && online_is_logged_on())
	{
		s_screen_parameters parameters;
		s_friend *player;
		s_record_pool *players;

		parameters.unused0c = 0;
		player = NULL;

		// The list sorts references so that each player keeps the same record.
		players = data;
		if (players && g_online_player_data.clan_member_reference_data)
		{
			s_friend_player_reference *reference = (s_friend_player_reference *)record_pool_lookup(
				g_online_player_data.clan_member_reference_data, *reference_index);

			if (reference)
			{
				player = (s_friend *)record_pool_lookup(players, reference->player_index);
			}
		}
		screen_parameters_initialize(&parameters, k_clan_submenu_open_flags, NULL, 1 << (*controller)->controller_index,
			_window_channel_submenu, k_window_channel_shared_window, 0);
		if (player)
		{
			// The empty row has no user ID. Only a member with invitation rights can enter a gamertag.
			if (player->xuid.qwUserID == 0)
			{
				long controller_index = (*controller)->controller_index;
				s_local_clan_info clan;

				if (player_slot_get_clan(controller_index, &clan))
				{
					// The packed roster entry has the rank at the same offset as s_clan_membership.
					s_player_clan_roster_entry membership;

					if (player_slot_get_clan_roster_entry(controller_index, &membership) &&
						((s_clan_membership *)&membership)->rank >= _clan_rank_may_invite)
					{
						window_manager_set_target_player(NULL, _target_player_clan_forget);
						name[0] = 0;
						virtual_keyboard_open((*controller)->controller_index,
							_virtual_keyboard_clan_invite_gamertag, name, XONLINE_GAMERTAG_SIZE);
					}
					else
					{
						dialog_ok_show(_window_channel_dialog, _dialog_clan_rank_too_low,
							k_window_channel_shared_window, 1 << controller_index, 0, 0);
					}
				}
				else if (!player_slot_live_tasks_pending(controller_index))
				{
					virtual_keyboard_open(controller_index, _virtual_keyboard_new_clan_name, 0, 0);
				}
			}
			else
			{
				// Clan members use the friend record format for the selected player.
				s_target_player_selection request;

				request.type = _target_player_friend;
				friend_get_online_friend(player, &request.friend_record);
				window_manager_set_target_player(&request, _target_player_clan_look_up);
				parameters.load = y_menu_select_clan_member;
				parameters.load(&parameters);
			}
			return;
		}
	}
	ui_play_sound(_ui_sound_error);
}

// Creates the tab bar with no tab focused until initialization.
// @retail 0x2b41bc
c_y_menu_tab_bar::c_y_menu_tab_bar(word user_flags) :
	c_ui_widget(_ui_widget_tab_bar, user_flags),
	focused(0)
{
}

/* Focus the first child before assigning widget IDs. */
// @retail 0x2b41db
void c_y_menu_tab_bar::initialize()
{
	if (child)
		focused = child;
	((c_widget *)this)->widget_assign_tree_ids();
}

// Handles tab navigation and returns true if the tab bar or the base widget handles the event.
// Left and right skip hidden tabs and wrap at the ends. With focus set, at least one tab must be visible.
// Both directions play the sound and count as handled even if focus stays put.
// The base widget handles other events.
// @retail 0x2b41ea
bool c_y_menu_tab_bar::on_event(s_widget_event *event)
{
	bool result = false;

	switch (event->type)
	{
	case _widget_event_right:
		if (focused)
		{
			c_ui_widget *tab = focused;

			// Moving right from the last visible tab reaches the first.
			do
			{
				if (tab->next)
				{
					tab = tab->next;
				}
				else
				{
					while (tab->previous)
					{
						tab = tab->previous;
					}
				}
			} while (tab && !tab->is_visible);
			if (tab && tab != focused)
			{
				focus_first_child(tab);
				focused = tab;
			}
		}
		ui_play_sound(_ui_sound_change_tab);
		result = true;
		break;
	case _widget_event_left:
		if (focused)
		{
			c_ui_widget *tab = focused;

			// Moving left from the first visible tab reaches the last.
			do
			{
				if (tab->previous)
				{
					tab = tab->previous;
				}
				else
				{
					while (tab->next)
					{
						tab = tab->next;
					}
				}
			} while (tab && !tab->is_visible);
			if (tab && tab != focused)
			{
				focus_first_child(tab);
				focused = tab;
			}
		}
		ui_play_sound(_ui_sound_change_tab);
		result = true;
		break;
	}
	if (!result)
		result = c_ui_widget::on_event(event);
	return result;
}

/* get_companion_entries supplies the menu's messages so each row can count those from its player.
   The player records themselves come from the list's data pool.
   The three parents of the list are the clan tab, the tab bar and the menu, in that order. */
void *c_y_menu_clan_list::get_companion_entries(long *count)
{
	c_online_y_menu_screen *screen = (c_online_y_menu_screen *)parent->parent->parent;

	*count = screen->message_count;
	return screen->messages;
}

/* Fill the row with the referenced player's details or the empty row's controls.
   Only the current tab fills its rows. Hide the row's groups if its player reference no longer resolves.
   parent->parent->parent is the menu, as in get_companion_entries. The cast to byte stands to match the original's code. */
// @retail 0x2b3fca
void c_y_menu_clan_list::bind_item_row(c_ui_widget *item, long unused)
{
	if ((byte)y_menu_clan_list_is_current((c_online_y_menu_screen *)parent->parent->parent))
	{
		long reference_index = online_is_logged_on() ? widget_as_list_row(item)->datum_index : NONE;
		s_friend *player = NULL;
		if (data && g_online_player_data.clan_member_reference_data)
		{
			s_friend_player_reference *reference = (s_friend_player_reference *)record_pool_lookup(
				g_online_player_data.clan_member_reference_data, reference_index);
			if (reference)
			{
				player = (s_friend *)record_pool_lookup(data, reference->player_index);
			}
		}
		if (player)
		{
			bool empty = true;
			if (player->xuid.qwUserID != 0)
			{
				empty = false;
			}
			y_menu_fill_player_row(this, false, empty, item, player);
		}
		else
		{
			widget_populate_item_groups(NULL, item, 0);
		}
	}
}
