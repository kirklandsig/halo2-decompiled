// @flags /O1 /Oi /Gr
/* The window manager opens the multiplayer pause menu in the window of the player who presses Start.
   The constructor of c_mp_pause_game_list adds a row for each action that the session rules and party
   leadership allow. Its handle_item runs the chosen action through one of the mp_pause_game_list_choose_
   functions. Without a suitable window, mp_pause_game_open returns a freed pointer. */

#include "base_definitions.h"
#include "globals.h"
#include "screen_widgets.h"
#include "user_interface_lists.h"
#include "player_slot_sign_in.h"
#include "dialog_screens.h"
#include "ui_widget_base.h"
#include "mp_pause_game.h"
#include "game_variant_validation.h"
#include "widget_buttons_and_text.h"
#include "record_pool.h"
#include "session_lobby.h"
#include "player_slot_state.h"
#include "network_session_leader_query.h"
#include "online_tasks.h"
#include "session_local_users.h"
#include "menu_screens.h"
#include "settings_menu_rows.h"
#include "player_slots.h"
#include "screen_ids.h"

/* The rows of the menu, in the order in which the list has them. */
enum e_mp_pause_game_item
{
	_mp_pause_game_item_quit = 0,
	_mp_pause_game_item_settings,
	_mp_pause_game_item_handicap,
	_mp_pause_game_item_change_teams,
	_mp_pause_game_item_squad_privacy,
	_mp_pause_game_item_end_game,
	k_mp_pause_game_item_count
};

/* Positions among the labels and images of _screen_match_paused. */
enum
{
	_mp_pause_label_subtitle = 1,
	_mp_pause_image_new_messages = 4
};

enum
{
	_text_quit_game = 0xa0001b7,
	_text_handicap = 0xc0001b9,
	_text_change_teams = 0xc0001ba,
	_text_squad_privacy = 0x1c0001bb,
	_text_end_game = 0x80001bd
};

class c_mp_pause_game_screen : public c_screen_with_menu
{
public:
	c_mp_pause_game_screen(long channel, long window_slot, word user_flags);

	virtual void update_tree();
	virtual bool on_event(s_widget_event *event);
	virtual void load(void *parameters);
	virtual screen_load_proc get_load_proc();

	c_mp_pause_game_list list;
};

// Queues the pause screen and returns its address, even if the window manager frees it.
// @retail 0x1475c7
c_ui_screen *__stdcall mp_pause_game_open(s_screen_parameters *parameters)
{
	c_mp_pause_game_screen *screen = new c_mp_pause_game_screen(parameters->channel, parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Attaches the action list to the multiplayer pause screen.
// @retail 0x147605
c_mp_pause_game_screen::c_mp_pause_game_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(_screen_match_paused, channel, window_slot, user_flags, &list),
	list(user_flags)
{
}

// Returns the function that reopens this screen when the player goes back.
// @retail 0x14763a
screen_load_proc c_mp_pause_game_screen::get_load_proc()
{
	return mp_pause_game_open;
}

/* Handles pause screen input and returns true if the event is handled. B or Back starts
   the closing animation, just as on the campaign pause screen. The base screen handles
   other events. */
bool c_mp_pause_game_screen::on_event(s_widget_event *event)
{
	bool result;

	if (event->type == _widget_event_button && (event->param == _gamepad_button_back || event->param == _gamepad_button_b))
	{
		start_animation(_widget_animation_close);
		result = true;
	}
	else
	{
		result = c_ui_screen::on_event(event);
	}
	return result;
}

/* Loads the multiplayer pause screen. Both pause screens use the online subtitle
   for non-guests when Xbox Live is connected. */
void c_mp_pause_game_screen::load(void *parameters)
{
	c_screen_with_menu::load(parameters);

	c_long_label_widget *text = (c_long_label_widget *)find_child(_ui_widget_label, _mp_pause_label_subtitle, false);
	if (text && online_is_logged_on() && !player_slot_is_guest(get_controller_index()))
	{
		widget_text_set_subtitle(text, _ui_subtitle_pause_while_online);
	}
}

// @retail 0x232091 deleting c_mp_pause_game_screen
// @retail 0x2320af destructor c_mp_pause_game_screen
// @retail 0x231f36 destructor c_mp_pause_game_list
// @retail 0x147640 destructor c_mp_pause_game_list_item

// @retail 0x231f18 deleting c_mp_pause_game_list

/* Sets the text of one pause menu row. The item number selects the text even when
   other rows are left out. */
// @retail 0x23284e
void c_mp_pause_game_list::bind_item_row(c_ui_widget *item, long unused)
{
	s_list_item_text table[k_mp_pause_game_item_count];

	table[0].item = _mp_pause_game_item_quit;
	table[0].string_handle = _text_quit_game;
	table[1].item = _mp_pause_game_item_settings;
	table[1].string_handle = _text_settings;
	table[2].item = _mp_pause_game_item_handicap;
	table[2].string_handle = _text_handicap;
	table[3].item = _mp_pause_game_item_change_teams;
	table[3].string_handle = _text_change_teams;
	table[4].item = _mp_pause_game_item_squad_privacy;
	table[4].string_handle = _text_squad_privacy;
	table[5].item = _mp_pause_game_item_end_game;
	table[5].string_handle = _text_end_game;
	list_item_set_table_text(this, item, table, 0, k_mp_pause_game_item_count);
}

/* Handles a confirmed quit and returns true to let the dialog close.
   A non-guest starts leaving the session for this machine when playing alone locally
   or when exactly one non-guest account is online locally. Otherwise the menu requests
   sign-out for the selected profile. */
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

// Requests the end of the game and returns true to close the dialog.
// @retail 0x232cfc
bool __stdcall mp_pause_game_end_game_confirmed(long controller_index)
{
	session_party_request_game_end();
	return true;
}

/* Chooses and opens the quit prompt according to party size, leadership and matchmaking rules.
   A confirmation prompt starts the pause menu's closing animation. When several accounts
   play online, an account holder with guests gets a warning instead of the option to sign
   out alone. That warning leaves the pause menu open. */
// @retail 0x2329a7
void mp_pause_game_list_choose_quit(c_ui_screen *screen, s_widget_event_header **controller)
{
	bool single_player_in_party = session_party_player_count() == 1;
	bool is_party_leader = network_session_manager_is_leader();
	bool single_machine_in_party = session_party_machine_count() == 1;
	long dialog_id;

	if (session_lobby_is_online())
	{
		long controller_index = (*controller)->controller_index;

		// Guests can quit separately from their account holder.
		if (player_slot_is_guest(controller_index))
		{
			dialog_id = _dialog_quit_as_guest;
		}
		else if (player_slots_count_online_accounts() != 1)
		{
			if (player_slot_count_guests(controller_index) > 0)
			{
				dialog_ok_show(screen->get_window_channel(), _dialog_guests_still_signed_in, screen->get_window_slot(), 1 << controller_index, 0, 0);
				return;
			}
			dialog_id = _dialog_quit_one_of_several_accounts;
		}
		else if (session_lobby_is_matchmaking())
		{
			// In a hopper (playlist) with party limits, split-screen players count as a party.
			if (session_hopper_has_party_limits())
			{
				if (single_player_in_party)
				{
					dialog_id = _dialog_quit_limited_hopper_alone;
				}
				else
				{
					dialog_id = is_party_leader ? _dialog_quit_limited_hopper_as_leader : _dialog_quit_limited_hopper_as_member;
				}
			}
			else if (!single_player_in_party && !single_machine_in_party)
			{
				dialog_id = is_party_leader ? _dialog_quit_open_hopper_as_leader : _dialog_quit_open_hopper_as_member;
			}
			else
			{
				dialog_id = _dialog_quit_open_hopper_alone;
			}
		}
		else if (!single_player_in_party && !single_machine_in_party)
		{
			dialog_id = is_party_leader ? _dialog_quit_online_game_as_leader : _dialog_quit_online_game_as_member;
		}
		else
		{
			dialog_id = _dialog_quit_online_game_alone;
		}
	}
	// Outside Xbox Live, also over System Link, only party size and leadership affect the prompt.
	else if (single_player_in_party)
	{
		dialog_id = _dialog_quit_network_game_alone;
	}
	else
	{
		dialog_id = is_party_leader ? _dialog_quit_network_game_as_leader : _dialog_quit_network_game_as_member;
	}
	dialog_confirm_show(screen->get_window_channel(), screen->get_window_slot(), 1 << (*controller)->controller_index, mp_pause_game_quit_confirmed, dialog_id);
	screen->start_animation(_widget_animation_close);
}

/* Returns true if Settings should open controller settings directly. Guests always
   go there. Other players get the full settings menu if they can use voice or the
   online service is connected. */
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

/* Opens either controller settings or the full player settings menu in the same window.
   The new screen accepts input only from the controller that selected Settings. */
// @retail 0x232aff
void mp_pause_game_list_choose_settings(c_ui_screen *screen, s_widget_event_header **controller)
{
	s_screen_parameters parameters;
	long window;
	long channel;

	parameters.unused0c = 0;
	if (mp_pause_game_controller_settings_only((*controller)->controller_index))
	{
		window = screen->get_window_slot();
		channel = screen->get_window_channel();
		screen_parameters_initialize((s_screen_parameters *)&parameters, 0, 0, 1 << (*controller)->controller_index, channel, window, (long)mp_controller_settings_screen_load);
	}
	else
	{
		window = screen->get_window_slot();
		channel = screen->get_window_channel();
		screen_parameters_initialize((s_screen_parameters *)&parameters, 0, 0, 1 << (*controller)->controller_index, channel, window, (long)mp_player_settings_screen_load);
	}
	parameters.load(&parameters);
}

// Closes the pause menu and opens handicap settings for this controller.
// @retail 0x232b63
void mp_pause_game_list_choose_handicap(c_ui_screen *screen, s_widget_event_header **controller)
{
	s_screen_parameters parameters;
	long window;
	long channel;

	screen->start_animation(_widget_animation_close);
	parameters.unused0c = 0;
	window = screen->get_window_slot();
	channel = screen->get_window_channel();
	screen_parameters_initialize((s_screen_parameters *)&parameters, 0, 0, 1 << (*controller)->controller_index, channel, window, (long)handicap_settings_screen_load);
	parameters.load(&parameters);
}

/* Returns true if the current game is custom and its variant allows team switching
   and either enables teams or allows players to have no team. Without a variant
   the result is false. */
// @retail 0x232d06
bool mp_pause_game_can_change_teams()
{
	bool result = false;
	s_game_variant *variant = (s_game_variant *)network_session_interface_get_game_variant();

	if (variant && session_lobby_is_custom_game())
	{
		if ((TEST_FIELD_BIT(variant->teams_enabled) || TEST_FIELD_BIT(variant->allows_no_team)) &&
			TEST_FIELD_BIT(variant->allows_team_switching))
		{
			result = true;
		}
	}
	return result;
}

/* Queues Change Teams if the session still allows switching. The rules can change while the menu is open. */
// @retail 0x232bb4
void mp_pause_game_list_choose_change_teams(c_ui_screen *screen, s_widget_event_header **controller)
{
	if (mp_pause_game_can_change_teams())
	{
		s_screen_parameters parameters;
		long window;
		long channel;

		parameters.unused0c = 0;
		window = screen->get_window_slot();
		channel = screen->get_window_channel();
		screen_parameters_initialize((s_screen_parameters *)&parameters, 0, 0, 1 << (*controller)->controller_index, channel, window, (long)mp_change_teams_screen_load);
		parameters.load(&parameters);
	}
}

// Opens squad privacy settings in the same window for this controller.
// @retail 0x232c05
void mp_pause_game_list_choose_squad_privacy(c_ui_screen *screen, s_widget_event_header **controller)
{
	s_screen_parameters parameters;
	long window;
	long channel;

	parameters.unused0c = 0;
	window = screen->get_window_slot();
	channel = screen->get_window_channel();
	screen_parameters_initialize((s_screen_parameters *)&parameters, 0, 0, 1 << (*controller)->controller_index, channel, window, (long)squad_privacy_screen_load);
	parameters.load(&parameters);
}

/* Asks the player to confirm ending the game and starts the pause menu's closing animation.
   Only players on the party leader's machine get this choice, and only outside matchmaking. */
// @retail 0x232c4d
void mp_pause_game_list_choose_end_game(c_ui_screen *screen, s_widget_event_header **controller)
{
	long mode = session_lobby_get_mode();

	if (network_session_manager_is_leader() && mode != _lobby_mode_matchmaking)
	{
		dialog_confirm_show(screen->get_window_channel(), screen->get_window_slot(), 1 << (*controller)->controller_index, mp_pause_game_end_game_confirmed, _dialog_end_game);
		screen->start_animation(_widget_animation_close);
	}
}

// @retail 0x2326bc
c_mp_pause_game_list_item::c_mp_pause_game_list_item()
{
}

/* Handles input on a focused menu row and returns true if the event is handled.
   Start, B and Back start the menu's closing animation. The base list entry
   handles other events. */
// @retail 0x2326ce
bool c_mp_pause_game_list_item::on_event(s_widget_event *event)
{
	if (event->type == _widget_event_button && (event->param == _gamepad_button_start || event->param == _gamepad_button_back || event->param == _gamepad_button_b))
	{
		get_screen()->start_animation(_widget_animation_close);
		return true;
	}
	return c_ui_list_entry::on_event(event);
}

/* Builds the pause menu rows and connects them to the selection handler.
   Quit, Settings and Handicap always appear. The session rules can add Change Teams.
   Players on the leader's machine also get Squad Privacy in System Link and online games,
   and End Game outside matchmaking. */
// @retail 0x232708
c_mp_pause_game_list::c_mp_pause_game_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_mp_pause_game_list::handle_item)
{
	long mode = session_lobby_get_mode();
	bool can_end = network_session_manager_is_leader() && mode != _lobby_mode_matchmaking;

	data = user_interface_data_new("mp pause game list", k_mp_pause_game_item_count, sizeof(s_list_item_record));
	record_pool_activate(data);
	((s_list_item_record *)data->data)[record_pool_allocate(data) & k_record_pool_index_mask].item = _mp_pause_game_item_quit;
	((s_list_item_record *)data->data)[record_pool_allocate(data) & k_record_pool_index_mask].item = _mp_pause_game_item_settings;
	((s_list_item_record *)data->data)[record_pool_allocate(data) & k_record_pool_index_mask].item = _mp_pause_game_item_handicap;
	if (mp_pause_game_can_change_teams())
	{
		((s_list_item_record *)data->data)[record_pool_allocate(data) & k_record_pool_index_mask].item = _mp_pause_game_item_change_teams;
	}
	if (network_session_manager_is_leader() && !session_lobby_is_offline())
	{
		((s_list_item_record *)data->data)[record_pool_allocate(data) & k_record_pool_index_mask].item = _mp_pause_game_item_squad_privacy;
	}
	if (can_end)
	{
		((s_list_item_record *)data->data)[record_pool_allocate(data) & k_record_pool_index_mask].item = _mp_pause_game_item_end_game;
	}
	delegate_register(&item_handlers, &handler);
}

/* Runs the chosen action. item points to a temporary copy of the selected row's datum index, or NONE for an empty row.
   The record stores the action number, which can differ from the row's position in the list. */
// @retail 0x2328b5
void c_mp_pause_game_list::handle_item(s_widget_event_header **controller, long *item)
{
	if (*item != NONE)
	{
		c_ui_screen *screen = get_screen();
		s_list_item_record *datum = &((s_list_item_record *)data->data)[*item & k_record_pool_index_mask];

		/* The extra reference matches the original's code. */
		s_list_item_record *const *datum_reference = &datum;
		switch ((*datum_reference)->item)
		{
		case _mp_pause_game_item_quit:
			mp_pause_game_list_choose_quit(screen, controller);
			break;
		case _mp_pause_game_item_settings:
			mp_pause_game_list_choose_settings(screen, controller);
			break;
		case _mp_pause_game_item_handicap:
			mp_pause_game_list_choose_handicap(screen, controller);
			break;
		case _mp_pause_game_item_change_teams:
			mp_pause_game_list_choose_change_teams(screen, controller);
			break;
		case _mp_pause_game_item_squad_privacy:
			mp_pause_game_list_choose_squad_privacy(screen, controller);
			break;
		default:
			mp_pause_game_list_choose_end_game(screen, controller);
			break;
		}
	}
}

/* Refreshes the player's new-message indicator and updates the widgets on the pause screen.
   Bitmap 4 is visible while that player has new messages. */
// @retail 0x23296e
void c_mp_pause_game_screen::update_tree()
{
	c_ui_widget *bitmap = find_child(_ui_widget_image, _mp_pause_image_new_messages, false);

	if (bitmap)
	{
		long controller = get_controller_index();

		if (controller != NONE)
		{
			bitmap->is_visible = ((s_player_slot_view *)g_player_slots)[controller].has_new_messages;
		}
	}
	c_ui_widget::update_tree();
}
