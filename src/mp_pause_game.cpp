// @flags /O1 /Oi /Gr
/* The window manager opens the multiplayer pause menu in the window of the player who presses Start.
   The session rules and party leadership determine which actions the menu offers. */

#include "base_definitions.h"
#include "globals.h"
#include "screen_widgets.h"
#include "user_interface_lists.h"
#include "player_slot_sign_in.h"
#include "dialog_screens.h"
#include "ui_widget_base.h"
#include "mp_pause_game.h"

class c_mp_pause_game_screen : public c_screen_with_menu
{
public:
	c_mp_pause_game_screen(long a, long b, word user_flags);

	virtual void v3();
	virtual bool v10(s_widget_event *event);
	virtual void v18(void *parameters);
	virtual screen_load_proc get_load_proc();

	c_mp_pause_game_list list;
};

// @retail 0x1475c7
c_ui_screen *__stdcall mp_pause_game_open(s_screen_parameters *parameters)
{
	c_mp_pause_game_screen *screen = new c_mp_pause_game_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x147605
c_mp_pause_game_screen::c_mp_pause_game_screen(long a, long b, word user_flags) :
	c_screen_with_menu(0xc3, a, b, user_flags, &list),
	list(user_flags)
{
}

// @retail 0x14763a
screen_load_proc c_mp_pause_game_screen::get_load_proc()
{
	return mp_pause_game_open;
}

/* B or Back closes the screen, just as on the campaign pause screen. */
bool c_mp_pause_game_screen::v10(s_widget_event *event)
{
	bool result;

	if (event->type == 5 && (event->param == 13 || event->param == 1))
	{
		start_animation(3);
		result = true;
	}
	else
	{
		result = c_ui_screen::v10(event);
	}
	return result;
}

void widget_text_set_subtitle(c_long_label_widget *widget, long subtitle_type);

/* Both pause screens use subtitle 14 for non-guests when the online service is connected. */
void c_mp_pause_game_screen::v18(void *parameters)
{
	c_screen_with_menu::v18(parameters);

	c_long_label_widget *text = (c_long_label_widget *)find_child(6, 1, false);
	if (text && online_is_logged_on() && !player_slot_is_guest(get_controller_index()))
	{
		widget_text_set_subtitle(text, 14);
	}
}

// @retail 0x232091 deleting c_mp_pause_game_screen
// @retail 0x2320af destructor c_mp_pause_game_screen
// @retail 0x231f36 destructor c_mp_pause_game_list
// @retail 0x147640 destructor c_mp_pause_game_list_item

// @retail 0x231f18 deleting c_mp_pause_game_list

/* The item number selects the label even when other menu choices are hidden. */
// @retail 0x23284e
void c_mp_pause_game_list::v20(c_ui_widget *item, long unused)
{
	s_list_item_text table[6];

	table[0].item = 0;
	table[0].string_handle = 0xa0001b7;
	table[1].item = 1;
	table[1].string_handle = 0x8000286;
	table[2].item = 2;
	table[2].string_handle = 0xc0001b9;
	table[3].item = 3;
	table[3].string_handle = 0xc0001ba;
	table[4].item = 4;
	table[4].string_handle = 0x1c0001bb;
	table[5].item = 5;
	table[5].string_handle = 0x80001bd;
	list_item_set_table_text(this, item, table, 0, 6);
}

long session_party_player_count(void);
long session_party_machine_count(void);
bool session_lobby_is_online(void);
bool player_slot_is_guest(long index);
short player_slots_count_online_accounts(void);
short player_slot_count_guests(long controller);
bool session_lobby_is_matchmaking(void);
bool session_hopper_has_party_limits(void);
long session_lobby_get_mode(void);
void session_lobby_begin_leave(long controller);
long session_party_local_player_count(void);
bool player_slot_can_use_voice(long index);
bool session_lobby_is_custom_game(void);
bool session_party_request_game_end(void);
bool network_session_manager_is_leader(void);
bool online_is_logged_on();
bool session_lobby_is_offline(void);
byte *network_session_interface_get_data_4db0(void);
c_ui_screen *__stdcall mp_controller_settings_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall mp_player_settings_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall handicap_settings_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall mp_change_teams_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall squad_privacy_screen_load(s_screen_parameters *parameters);

/* A non-guest starts leaving the session for this machine when playing alone locally or using
   the only active non-guest account. Otherwise the menu requests sign-out for the selected profile. */
// @retail 0x232c9e
bool __stdcall mp_pause_game_quit_confirmed(long controller_index)
{
	bool alone = session_party_local_player_count() == 1;

	if (!player_slot_is_guest(controller_index) && (alone || player_slots_count_online_accounts() == 1))
	{
		session_lobby_begin_leave(controller_index);
		g_session_lobby_state.leave_was_chosen = true;
	}
	else
	{
		s_player_slot_profile *profile = player_slot_profile_get(controller_index);

		profile->callback = 0;
		profile->sign_out();
	}
	return true;
}

// @retail 0x232cfc
bool __stdcall mp_pause_game_end_game_confirmed(long controller_index)
{
	session_party_request_game_end();
	return true;
}

/* The quit prompt depends on party size, leadership and matchmaking rules.
   When several accounts play online, an account holder with guests gets a warning
   instead of the option to sign out alone. */
// @retail 0x2329a7
void mp_pause_game_list_choose_quit(c_ui_screen *screen, s_controller_reference **controller)
{
	bool host = session_party_player_count() == 1;
	bool live = network_session_manager_is_leader();
	bool alone = session_party_machine_count() == 1;
	long dialog_id;

	if (session_lobby_is_online())
	{
		long controller_index = (*controller)->controller_index;

		if (player_slot_is_guest(controller_index))
		{
			dialog_id = 0xba;
		}
		else if (player_slots_count_online_accounts() != 1)
		{
			if (player_slot_count_guests(controller_index) > 0)
			{
				dialog_ok_show(screen->v20(), 0x88, screen->v21(), 1 << controller_index, 0, 0);
				return;
			}
			dialog_id = 7;
		}
		else if (session_lobby_is_matchmaking())
		{
			if (session_hopper_has_party_limits())
			{
				if (host)
				{
					dialog_id = 0xbb;
				}
				else
				{
					dialog_id = live ? 0xb1 : 0xb2;
				}
			}
			else if (!host && !alone)
			{
				dialog_id = live ? 0xbd : 0xbe;
			}
			else
			{
				dialog_id = 0xbc;
			}
		}
		else if (!host && !alone)
		{
			dialog_id = live ? 0xb3 : 0xb5;
		}
		else
		{
			dialog_id = 0xb4;
		}
	}
	else if (host)
	{
		dialog_id = 0xb0;
	}
	else
	{
		dialog_id = live ? 0xa1 : 0x37;
	}
	dialog_choice_show_default(screen->v20(), screen->v21(), 1 << (*controller)->controller_index, mp_pause_game_quit_confirmed, dialog_id);
	screen->start_animation(3);
}

/* Guests go straight to controller settings. Other players get the full settings menu
   if they can use voice or the online service is connected. */
// @retail 0x2b505c
bool __stdcall mp_pause_game_controller_settings_only(long controller_index)
{
	bool result = true;

	if (!player_slot_is_guest(controller_index))
	{
		if (player_slot_can_use_voice(controller_index))
		{
			result = false;
		}
		if (online_is_logged_on())
		{
			result = false;
		}
	}
	return result;
}

/* The chosen settings screen opens in the same window and accepts input only from the
   controller that selected Settings. */
// @retail 0x232aff
void mp_pause_game_list_choose_settings(c_ui_screen *screen, s_controller_reference **controller)
{
	s_screen_parameters parameters;
	long window;
	long channel;

	parameters.field_c = 0;
	if (mp_pause_game_controller_settings_only((*controller)->controller_index))
	{
		window = screen->v21();
		channel = screen->v20();
		screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index, channel, window, (long)mp_controller_settings_screen_load);
	}
	else
	{
		window = screen->v21();
		channel = screen->v20();
		screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index, channel, window, (long)mp_player_settings_screen_load);
	}
	parameters.load(&parameters);
}

// @retail 0x232b63
void mp_pause_game_list_choose_handicap(c_ui_screen *screen, s_controller_reference **controller)
{
	s_screen_parameters parameters;
	long window;
	long channel;

	screen->start_animation(3);
	parameters.field_c = 0;
	window = screen->v21();
	channel = screen->v20();
	screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index, channel, window, (long)handicap_settings_screen_load);
	parameters.load(&parameters);
}

/* A custom game must allow switching and either use teams or allow players to have no team. */
// @retail 0x232d06
bool mp_pause_game_can_change_teams()
{
	bool result = false;
	s_mp_pause_session_view *session = (s_mp_pause_session_view *)network_session_interface_get_data_4db0();

	if (session && session_lobby_is_custom_game())
	{
		if ((TEST_FIELD_BIT(session->teams_enabled) || TEST_FIELD_BIT(session->allows_no_team)) && TEST_FIELD_BIT(session->allows_team_switching))
		{
			result = true;
		}
	}
	return result;
}

/* Check the session rules again in case they changed while the menu was open. */
// @retail 0x232bb4
void mp_pause_game_list_choose_change_teams(c_ui_screen *screen, s_controller_reference **controller)
{
	if (mp_pause_game_can_change_teams())
	{
		s_screen_parameters parameters;
		long window;
		long channel;

		parameters.field_c = 0;
		window = screen->v21();
		channel = screen->v20();
		screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index, channel, window, (long)mp_change_teams_screen_load);
		parameters.load(&parameters);
	}
}

// @retail 0x232c05
void mp_pause_game_list_choose_squad_privacy(c_ui_screen *screen, s_controller_reference **controller)
{
	s_screen_parameters parameters;
	long window;
	long channel;

	parameters.field_c = 0;
	window = screen->v21();
	channel = screen->v20();
	screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index, channel, window, (long)squad_privacy_screen_load);
	parameters.load(&parameters);
}

/* Only the party leader can end a game, and matchmaking (mode 6) never offers this choice. */
// @retail 0x232c4d
void mp_pause_game_list_choose_end_game(c_ui_screen *screen, s_controller_reference **controller)
{
	long state = session_lobby_get_mode();

	if (network_session_manager_is_leader() && state != 6)
	{
		dialog_choice_show_default(screen->v20(), screen->v21(), 1 << (*controller)->controller_index, mp_pause_game_end_game_confirmed, 0xaf);
		screen->start_animation(3);
	}
}

// @retail 0x2326bc
c_mp_pause_game_list_item::c_mp_pause_game_list_item()
{
}

/* While a list item has focus, Start closes the menu as well as B and Back. */
// @retail 0x2326ce
bool c_mp_pause_game_list_item::v10(s_widget_event *event)
{
	if (event->type == 5 && (event->param == 0xc || event->param == 0xd || event->param == 1))
	{
		get_screen()->start_animation(3);
		return true;
	}
	return c_ui_list_entry::v10(event);
}

/* Quit, Settings and Handicap always appear. The session rules can add Change Teams.
   The leader also gets Squad Privacy in System Link and online games, and End Game
   outside matchmaking. */
// @retail 0x232708
c_mp_pause_game_list::c_mp_pause_game_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_mp_pause_game_list::handle_item)
{
	long state = session_lobby_get_mode();
	bool can_end = network_session_manager_is_leader() && state != 6;

	data = user_interface_data_new("mp pause game list", 6, 4);
	record_pool_activate(data);
	((s_list_item_datum *)data->data)[record_pool_allocate(data) & 0xffff].item = 0;
	((s_list_item_datum *)data->data)[record_pool_allocate(data) & 0xffff].item = 1;
	((s_list_item_datum *)data->data)[record_pool_allocate(data) & 0xffff].item = 2;
	if (mp_pause_game_can_change_teams())
	{
		((s_list_item_datum *)data->data)[record_pool_allocate(data) & 0xffff].item = 3;
	}
	if (network_session_manager_is_leader() && !session_lobby_is_offline())
	{
		((s_list_item_datum *)data->data)[record_pool_allocate(data) & 0xffff].item = 4;
	}
	if (can_end)
	{
		((s_list_item_datum *)data->data)[record_pool_allocate(data) & 0xffff].item = 5;
	}
	delegate_register(&item_handlers, &handler);
}

/* The selected list entry stores the action number, which can differ from its position in the list. */
// @retail 0x2328b5
void c_mp_pause_game_list::handle_item(s_controller_reference **controller, long *item)
{
	if (*item != NONE)
	{
		c_ui_screen *screen = get_screen();
		s_list_item_datum *datum = &((s_list_item_datum *)data->data)[*item & 0xffff];

		/* The extra reference matches the original's code. */
		s_list_item_datum *const *datum_reference = &datum;
		switch ((*datum_reference)->item)
		{
		case 0:
			mp_pause_game_list_choose_quit(screen, controller);
			break;
		case 1:
			mp_pause_game_list_choose_settings(screen, controller);
			break;
		case 2:
			mp_pause_game_list_choose_handicap(screen, controller);
			break;
		case 3:
			mp_pause_game_list_choose_change_teams(screen, controller);
			break;
		case 4:
			mp_pause_game_list_choose_squad_privacy(screen, controller);
			break;
		default:
			mp_pause_game_list_choose_end_game(screen, controller);
			break;
		}
	}
}

/* Each player's pause screen shows bitmap 4 when that player's messages change. */
// @retail 0x23296e
void c_mp_pause_game_screen::v3()
{
	c_ui_widget *bitmap = find_child(8, 4, false);

	if (bitmap)
	{
		long controller = get_controller_index();

		if (controller != NONE)
		{
			bitmap->is_visible = ((s_player_slot_pause_view *)g_player_slots)[controller].bitmap_shown;
		}
	}
	c_ui_widget::v3();
}
