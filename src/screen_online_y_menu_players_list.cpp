// @flags /O1 /Oi /Gr
/* The online Y menu displays clan members and provides a row for entering a gamertag. Its tab bar moves
   focus among visible tabs. */

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include "data_array.h"
#include "screen_widgets.h"
#include "dialog_screens.h"
#include "ui_widget_base.h"
#include "player_slot_online_status.h"
#include "online_y_menu.h"

struct s_message;
void screen_parameters_initialize(s_message *message, word a, dword *id, short b, long c, long d, long e);
void virtual_keyboard_open(long controller, long type, word *name, long maximum_count);
void ui_play_sound(long sound);
struct s_friend;
void friend_get_online_friend(s_friend const *player, XONLINE_FRIEND *result);
bool player_slot_live_tasks_pending(long index);
c_ui_screen *__stdcall y_menu_select_clan_member(s_screen_parameters *parameters);

#pragma pack(push, 2)
struct s_player_identity
{
	unsigned __int64 id;
	byte data[0x6a2 - 8];
};
#pragma pack(pop)

bool player_slot_get_identity(long index, s_player_identity *identity);

/* The window manager uses this request to select the target player. */
struct s_name_request
{
	long type;
	XONLINE_FRIEND target_friend;
	byte unknown[0x78 - 4 - sizeof(XONLINE_FRIEND)];
};

void __stdcall window_manager_set_target_player(s_name_request *request, long flag);

#pragma pack(push, 4)
struct s_friend_view
{
	byte unknown00[4];
	unsigned __int64 xuid;
};
#pragma pack(pop)

/* Each row refers to a player by index in a separate pool. */
struct s_player_reference_view
{
	byte unknown00[4];
	long player_index;
};

struct s_player_status_view
{
	byte unknown00[0x1c];
	long clan_rank;
};

// @retail 0x2b3f15
c_y_menu_players_list::c_y_menu_players_list(word user_flags) :
	c_y_menu_list(user_flags),
	item_count(NONE),
	handler(this, (list_item_method)&c_y_menu_players_list::handle_item)
{
	delegate_register(&item_handlers, &handler);
}

/* The list borrows the online record pool and leaves its lifetime to the owner. */
// @retail 0x2b3f78
void c_y_menu_players_list::v1()
{
	data = g_online_player_data.clan_members_list;
	item_count = NONE;
	((c_widget *)this)->owns_record_pool = 0;
	((c_widget *)this)->c_widget::v9();
}

/* Reassign rows when the number of clan members changes. */
// @retail 0x2b3f90
void c_y_menu_players_list::v3()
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
	((c_widget *)this)->c_widget::v11();
}

/* Selecting a member opens that player's screen. A zero player ID marks the empty row, where the user's
   identity and clan rank determine whether to prompt for a gamertag. */
// @retail 0x2b4059
void c_y_menu_players_list::handle_item(s_controller_reference **controller, long *item)
{
	if (*item != NONE && online_is_logged_on())
	{
		s_screen_parameters parameters;
		s_friend_view *player;
		s_record_pool *players;

		parameters.field_c = 0;
		player = 0;
		players = data;
		if (players && g_online_player_data.clan_member_reference_data)
		{
			s_player_reference_view *reference = (s_player_reference_view *)record_pool_lookup(g_online_player_data.clan_member_reference_data, *item);

			if (reference)
			{
				player = (s_friend_view *)record_pool_lookup(players, reference->player_index);
			}
		}
		screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index, 3, 4, 0);
		if (player)
		{
			if (player->xuid == 0)
			{
				long controller_index = (*controller)->controller_index;
				s_player_identity identity;

				if (player_slot_get_identity(controller_index, &identity))
				{
					s_player_slot_blockb82 block;

					if (player_slot_get_online_status(controller_index, &block) && ((s_player_status_view *)&block)->clan_rank >= 1)
					{
						window_manager_set_target_player(0, 1);
						name[0] = 0;
						virtual_keyboard_open((*controller)->controller_index, 0xd, name, 0x10);
					}
					else
					{
						dialog_ok_show(1, 0x5d, 4, 1 << controller_index, 0, 0);
					}
				}
				else if (!player_slot_live_tasks_pending(controller_index))
				{
					virtual_keyboard_open(controller_index, 0x10, 0, 0);
				}
			}
			else
			{
				s_name_request request;

				request.type = 2;
				friend_get_online_friend((s_friend const *)player, &request.target_friend);
				window_manager_set_target_player(&request, 0);
				parameters.load = y_menu_select_clan_member;
				parameters.load(&parameters);
			}
			return;
		}
	}
	ui_play_sound(2);
}

// @retail 0x2b41bc
c_y_menu_tab_bar::c_y_menu_tab_bar(word user_flags) :
	c_ui_widget(5, user_flags),
	focused(0)
{
}

/* Focus the first child before assigning widget IDs. */
// @retail 0x2b41db
void c_y_menu_tab_bar::v1()
{
	if (child)
		focused = child;
	((c_widget *)this)->widget_assign_tree_ids();
}

/* Left and right skip hidden tabs and wrap at the ends. */
// @retail 0x2b41ea
bool c_y_menu_tab_bar::v10(s_widget_event *event)
{
	bool result = false;

	switch (event->type)
	{
	case 4:
		if (focused)
		{
			c_ui_widget *tab = focused;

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
				v7(tab);
				focused = tab;
			}
		}
		ui_play_sound(9);
		result = true;
		break;
	case 2:
		if (focused)
		{
			c_ui_widget *tab = focused;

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
				v7(tab);
				focused = tab;
			}
		}
		ui_play_sound(9);
		result = true;
		break;
	}
	if (!result)
		result = c_ui_widget::v10(event);
	return result;
}

/* The menu three levels above the list holds the user's pending online messages. */
void *c_y_menu_players_list::get_items(long *count)
{
	c_online_y_menu_screen *screen = (c_online_y_menu_screen *)parent->parent->parent;

	*count = screen->message_count;
	return screen->messages;
}

bool online_is_logged_on();
struct s_y_menu_players_screen_view;
long y_menu_players_list_is_current(s_y_menu_players_screen_view *screen);
void widget_populate_item_groups(s_widget_item *items, c_ui_widget *widget, long count);
void __stdcall y_menu_fill_player_row(c_y_menu_list *list, bool friends, bool empty,
    c_ui_widget *item, s_friend *datum);

/* Only the current tab fills its rows. Clear the row if its player reference no longer resolves. */
// @retail 0x2b3fca
void c_y_menu_players_list::v20(c_ui_widget *item, long unused)
{
    if ((byte)y_menu_players_list_is_current((s_y_menu_players_screen_view *)parent->parent->parent))
    {
        long index = online_is_logged_on() ? widget_item(item)->datum_index : NONE;
        s_friend *entry = 0;
        if (data && g_online_player_data.clan_member_reference_data)
        {
            s_player_reference_view *reference = (s_player_reference_view *)record_pool_lookup(g_online_player_data.clan_member_reference_data, index);
            if (reference)
                entry = (s_friend *)record_pool_lookup(data, reference->player_index);
        }
        if (entry)
        {
            bool empty = true;
            if (((s_friend_view *)entry)->xuid != 0)
                empty = false;
            y_menu_fill_player_row(this, false, empty, item, entry);
        }
        else
            widget_populate_item_groups(0, item, 0);
    }
}
