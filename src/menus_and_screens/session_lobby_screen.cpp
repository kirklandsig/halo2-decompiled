// @flags /O1 /Gr
/* The lobby builds the player list from the party and shows the game settings, status and countdown.
   network_session_screens.cpp holds the rest of the screen: the countdown, the player list, the leader's
   buttons and the input handlers that let each local player choose a team.
   Start at c_session_lobby_screen::update_tree, at the end. */

#include "session_lobby_screen.h"
#include "base_definitions.h"
#include <stdlib.h>
#include <string.h>
#include "menu_screens.h"
#include "session_lobby.h"
#include "network_session_leader_query.h"
#include "window_manager_hopper.h"
#include "record_pool.h"
#include "ui_drawing_and_resources.h"
#include "network_session_screens.h"
#include "window_manager.h"
#include "text_layout.h"
#include "session_local_users.h"
#include "player_slot_state.h"
#include "settings_menu_rows.h"
#include "player_slots.h"
#include "game_variant_validation.h"
#include "screen_ids.h"
#include "network_session_records.h"

// Starts with the team selector closed and no team chosen.
// @retail 0x24fa12
c_session_lobby_local_team::c_session_lobby_local_team()
{
	team = NONE;
	is_selector_open = false;
}

/* The prompts at the foot of the lobby. */
enum
{
	_text_lobby_help_leader = 0x26000216,
	_text_lobby_help_leader_with_teams = 0x25000217,
	_text_lobby_help_member = 0x1e000218,
	_text_lobby_help_member_with_teams = 0x1d000219,
	_text_lobby_help_member_starting = 0x2000021a,
	_text_lobby_help_leader_starting = 0x2700021b
};

/* Messages chosen by the team limit, the leader's activity or the reason for a countdown delay. */
enum
{
	_text_lobby_limit_of_2_teams = 0xc0001e5,
	_text_lobby_limit_of_3_teams,
	_text_lobby_limit_of_4_teams,
	_text_lobby_limit_of_5_teams,
	_text_lobby_limit_of_6_teams,
	_text_lobby_limit_of_7_teams,
	_text_lobby_limit_of_8_teams,
	_text_lobby_campaign_needs_two_players = 0xe0001ec,
	_text_lobby_waiting_for_leader = 0x100001ed,
	_text_lobby_leader_in_settings = 0x170001ee,
	_text_lobby_starting_for_leader = 0x200001f0,
	_text_lobby_starting_for_member = 0x2b00020b,
	_text_lobby_player_delays_start = 0x1b00020c,
	_text_lobby_leader_delays_start = 0x1200020d,
	_text_lobby_loading_campaign_level = 0x1500015d
};

/* The font whose digits the lobby requests, a slot of g_font_index_table. */
enum { k_lobby_digits_font = 4 };

/* Returns 1 if any controller has its team selector open, which keeps the Start and Settings buttons from
   taking focus. */
// @retail 0x24fa23
long session_lobby_screen_is_any_team_selector_open(c_session_lobby_screen const *screen)
{
	return screen->teams[0].is_selector_open || screen->teams[1].is_selector_open ||
		screen->teams[2].is_selector_open || screen->teams[3].is_selector_open;
}

// Returns the callback that opens this lobby again.
// @retail 0x24fa1d
screen_load_proc c_session_lobby_screen::get_load_proc()
{
	return session_lobby_screen_load;
}

/* Queues the lobby screen in the requested window and returns it. */
// @retail 0x24fa4c
c_ui_screen *__stdcall session_lobby_screen_load(s_screen_parameters *parameters)
{
	c_session_lobby_screen *screen = new c_session_lobby_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);
	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Sets up both buttons and starts on the custom game pane with no countdown.
// Start is button 0 and Settings is button 1 in the screen definition.
// The shared handler uses these indices to tell which button the player pressed.
// @retail 0x24fa88
c_session_lobby_screen::c_session_lobby_screen(long channel, long window_slot, word user_flags) :
	c_ui_screen(_screen_lobby, channel, window_slot, user_flags),
	start_button(0, user_flags),
	settings_button(1, user_flags),
	leader_buttons_enabled(true),
	was_start_button_focused(true),
	was_team_game(0),
	closed_settings_screens(false),
	countdown_seconds(NONE),
	three_seconds_left_time(0),
	current_pane(_lobby_pane_custom_game),
	settings_invalid(false),
	start_handler(this, (session_choice_method)&c_session_lobby_screen::handle_lobby_choice),
	settings_handler(this, (session_choice_method)&c_session_lobby_screen::handle_lobby_choice),
	unused1460(false),
	unused1464(0),
	is_session_search_open(false),
	unused146c(NONE),
	status_shown_time(0)
{
}

// @retail 0x24fba2 destructor c_session_lobby_screen

// @retail 0x24fb86 deleting c_session_lobby_screen

/* The Xbox Live menu sets this flag when the player chooses the last playlist again. */
extern bool g_session_lobby_countdown_requested;

/* Tries to start the matchmaking countdown or checks the game settings when the player enters the lobby.
   In matchmaking, the leader tries to start the countdown if the player chose the last playlist again
   and the party qualifies. A failed start plays the error sound. Outside matchmaking, the lobby marks
   invalid settings for the next update. */
// @retail 0x24fbea
void session_lobby_screen_enter(c_session_lobby_screen *screen)
{
	if (session_lobby_is_matchmaking())
	{
		if (network_session_manager_is_leader() && g_session_lobby_countdown_requested &&
			session_lobby_can_enter_hopper(window_manager_get_hopper_index()))
		{
			session_lobby_set_hopper(window_manager_get_hopper_index());
			if (!session_lobby_advance_countdown(player_slot_find_signed_in(_signed_in_player_any),
				k_countdown_least_seconds, k_countdown_least_seconds))
			{
				ui_play_sound(_ui_sound_error);
			}
		}
	}
	else if (!session_lobby_has_valid_game())
	{
		screen->settings_invalid = true;
	}
}

/* Switches the screen to the pane for the party's kind of game. Offline, system link and online games share
   the campaign and custom game panes. The current pane stays visible until the session has a known lobby mode. */
// @retail 0x24ff0a
void session_lobby_screen_update_pane(c_session_lobby_screen *screen)
{
	short selected_pane = _lobby_pane_custom_game;

	switch (session_lobby_get_mode())
	{
	case _lobby_mode_local_campaign:
		selected_pane = _lobby_pane_campaign;
		break;
	case _lobby_mode_local_custom_game:
		selected_pane = _lobby_pane_custom_game;
		break;
	case _lobby_mode_system_link_campaign:
		selected_pane = _lobby_pane_campaign;
		break;
	case _lobby_mode_system_link_custom_game:
		selected_pane = _lobby_pane_custom_game;
		break;
	case _lobby_mode_online_campaign:
		selected_pane = _lobby_pane_campaign;
		break;
	case _lobby_mode_online_custom_game:
		selected_pane = _lobby_pane_custom_game;
		break;
	case _lobby_mode_matchmaking:
		selected_pane = _lobby_pane_matchmaking;
		break;
	default:
		selected_pane = screen->current_pane;
		break;
	}
	if (selected_pane != screen->current_pane)
	{
		long pane = selected_pane;

		// select_pane reads the low half of the original's 32-bit pane index.
		screen->select_pane((short *)&pane);
		screen->current_pane = selected_pane;
	}
}

/* Chooses the prompt at the foot of the lobby. The leader and other players see different prompts.
   Before the countdown, the prompt also depends on whether players can choose teams.
   Only custom games with teams allow this. */
// @retail 0x24ff61
void session_lobby_screen_update_help_text(c_ui_widget *screen, bool leads_party, s_game_variant *variant)
{
	c_label_widget_base *text = (c_label_widget_base *)screen->find_child(_ui_widget_label, _lobby_label_help, false);

	if (text)
	{
		long string_handle;

		if (session_lobby_is_counting_down_starting_or_playing())
		{
			string_handle = leads_party ? _text_lobby_help_leader_starting : _text_lobby_help_member_starting;
		}
		else
		{
			if (leads_party)
			{
				string_handle = (byte)session_lobby_is_team_game(variant) ? _text_lobby_help_leader_with_teams :
					_text_lobby_help_leader;
			}
			else
			{
				string_handle = (byte)session_lobby_is_team_game(variant) ? _text_lobby_help_member_with_teams :
					_text_lobby_help_member;
			}
		}
		text->widget_text_set_from_screen(string_handle);
	}
}

/* Builds the lobby screen and gives Start the initial focus. Start and Settings both call handle_lobby_choice.
   A return to the lobby skips the entry checks and any automatic countdown. */
// @retail 0x24fc53
void c_session_lobby_screen::load(void *parameters)
{
	/* The lookup records a missing screen definition even when its result is ignored. */
	volatile long definition_index = ui_definition_get_screen_tag(screen_id);
	c_ui_widget *buttons[] = { &start_button, &settings_button };
	s_screen_layout layout =
	{
		0,
		1,
		{
			{ (long)NUMBEROF(buttons), buttons, 0, 0 }
		}
	};

	build(&layout);
	delegate_register(&start_button.handlers, &start_handler);
	delegate_register(&settings_button.handlers, &settings_handler);
	unused1464 = 0;
	unused146c = NONE;
	is_session_search_open = false;
	unused1460 = false;
	c_ui_widget::initialize();
	focus_first_child(&start_button);
	if (!(((s_screen_parameters const *)parameters)->open_flags & k_screen_is_return_flag))
	{
		session_lobby_screen_enter(this);
	}
	/* This requests the digits that are missing in the font. The lobby does not wait for them. */
	text_string_is_ready((word const *)L"0123456789", k_lobby_digits_font);
	g_session_lobby_countdown_requested = false;
}

/* Releases the resources of the child widgets. If is_session_search_open is set, it first closes the search for
   sessions, but nothing sets that flag. */
// @retail 0x24fd21
void c_session_lobby_screen::dispose()
{
	if (is_session_search_open)
	{
		session_search_menu_close();
		is_session_search_open = false;
	}
	c_ui_widget::dispose();
}

/* Compares two party slot indices by their players' teams, for qsort. The assigned teams count, even while a player
   on this machine is choosing another. */
// @retail 0x24fd41
int __cdecl session_lobby_player_compare_team(void const *left, void const *right)
{
	/* Taking the address of the left slot pointer keeps it on the stack to match the original's code. */
	void const *const *left_slot_ref = &left;
	s_player_properties *left_player =
		(s_player_properties *)session_party_get_player_properties(*(long const *)*left_slot_ref);
	s_player_properties *right_player =
		(s_player_properties *)session_party_get_player_properties(*(long const *)right);
	char left_team = left_player->team;
	char right_team = right_player->team;

	return left_team > right_team ? 1 : left_team < right_team ? -1 : 0;
}

/* Shows what the lobby waits for. The console needs two local players for campaign co-op. The port can
   allow more. A multiplayer map limits the number of teams.
   During the countdown the text tells a player's delay from a wait for all machines to be ready. */
// @retail 0x24ffc9
void session_lobby_screen_update_status_text(c_session_lobby_screen *screen, bool leads_party)
{
	/* The screen pointer stays on the stack and each pane has its own case to match the original's code.
	   All three use the same status label. */
	c_session_lobby_screen *const *screen_reference = &screen;
	short text_index;

	switch ((*screen_reference)->current_pane)
	{
	case _lobby_pane_custom_game:
		text_index = _lobby_label_status;
		break;
	case _lobby_pane_campaign:
		text_index = _lobby_label_status;
		break;
	case _lobby_pane_matchmaking:
		text_index = _lobby_label_status;
		break;
	default:
		text_index = NONE;
		break;
	}
	c_label_widget_base *text = (c_label_widget_base *)(*screen_reference)->find_text(text_index);
	if (text)
	{
		/* Choose the message for the status of the lobby. */
		long state = session_lobby_get_status(0);
		long string_handle;

		switch (state)
		{
		case _lobby_status_counting_down:
		{
			// Delays on the leader's machine count as the leader's own.
			long player_index = network_session_interface_find_delaying_player();

			if (player_index != NONE)
			{
				string_handle = session_leader_has_player(player_index) ? _text_lobby_leader_delays_start :
					_text_lobby_player_delays_start;
			}
			else if (session_countdown_is_waiting())
			{
				string_handle = session_lobby_is_campaign() ? _text_lobby_loading_campaign_level :
					_text_lobby_loading_map;
			}
			else
			{
				string_handle = leads_party ? _text_lobby_starting_for_leader : _text_lobby_starting_for_member;
			}
			break;
		}
		case _lobby_status_waiting_for_leader:
			string_handle = session_leader_is_in_settings() ? _text_lobby_leader_in_settings :
				_text_lobby_waiting_for_leader;
			break;
		case _lobby_status_wrong_players_or_teams:
			// Campaign counts local players while multiplayer counts teams.
			if (session_lobby_is_campaign())
			{
				string_handle = _text_lobby_campaign_needs_two_players;
			}
			else
			{
				switch (session_lobby_get_maximum_teams())
				{
				case 2:
					string_handle = _text_lobby_limit_of_2_teams;
					break;
				case 3:
					string_handle = _text_lobby_limit_of_3_teams;
					break;
				case 4:
					string_handle = _text_lobby_limit_of_4_teams;
					break;
				case 5:
					string_handle = _text_lobby_limit_of_5_teams;
					break;
				case 6:
					string_handle = _text_lobby_limit_of_6_teams;
					break;
				case 7:
					string_handle = _text_lobby_limit_of_7_teams;
					break;
				case 8:
					string_handle = _text_lobby_limit_of_8_teams;
					break;
				default:
					// Unlisted limits use the warning for two teams.
					string_handle = _text_lobby_limit_of_2_teams;
					break;
				}
			}
			break;
		default:
			string_handle = session_lobby_status_string(state);
			break;
		}
		if (state == _lobby_status_ready)
		{
			/* The best host's upload rate sets this limit, subject to a configured minimum.
			   The warning about too many players takes precedence over the leader's start prompt. */
			long limit = network_session_interface_player_limit();

			if (session_party_player_count() > limit)
			{
				string_handle = (*screen_reference)->get_definition_value(k_screen_text_block,
					_screen_text_too_many_players);
			}
		}
		text->widget_text_set_from_screen(string_handle);

		/* The text pulses for some statuses. */
		c_ui_text_base *text_object = text->widget_get_text();

		if (session_lobby_status_is_pulsing(state))
		{
			text_object->flags |= k_text_pulses_flag;
		}
		else
		{
			text_object->flags &= ~k_text_pulses_flag;
		}
	}
}

long player_slot_iterate_next(long player_index);

/* The inline fill of unused slots matches the original's code. */
#pragma intrinsic(memset)

/* Refreshes the whole lobby each frame: the countdown, the active pane and the list of players. Controllers are
   matched to party slots first. Outside campaign play, a team variant groups the player rows by team. */
// @retail 0x24fd74
void c_session_lobby_screen::update_tree()
{
	long lobby_mode = session_lobby_get_mode();
	s_game_variant *variant = (s_game_variant *)network_session_interface_get_game_variant();
	bool leads_party = network_session_manager_is_leader();
	bool is_campaign = session_lobby_is_campaign();

	if (variant && variant->engine_type == _match_engine_inactive)
	{
		variant = 0;
	}
	if (settings_invalid && session_lobby_repair_custom_game())
	{
		settings_invalid = false;
	}
	/* The controls use the signed-in players' mask. The screen itself also accepts new players.
	   Its flags are written as a short to match the original's code. */
	set_user_flags(player_slots_signed_in_mask());
	*(short *)&user_flags = NONE;
	/* Only a custom game with teams allows local players to choose a team. */
	if (!(byte)session_lobby_is_team_game(variant))
	{
		for (long controller = 0; controller != NONE; controller = player_slot_iterate_next(controller))
		{
			teams[controller].is_selector_open = false;
			teams[controller].team = NONE;
		}
	}

	/* Map controllers to party slots before sorting the occupied slots into display order.
	   The player list uses this mapping to show each local player's pending team choice. */
	long controller_players[k_player_slot_count];
	for (long controller = 0; controller != NONE; controller = player_slot_iterate_next(controller))
	{
		controller_players[controller] = session_party_find_controller_player(controller);
	}
	long player_count = 0;
	long players[MAXIMUM_PLAYERS_PER_SESSION];
	memset(players, 0xff, sizeof(players)); /* NONE in every entry */
	for (long player_index = 0; player_index < MAXIMUM_PLAYERS_PER_SESSION; ++player_index)
	{
		if (session_party_has_player(player_index))
		{
			players[player_count++] = player_index;
		}
	}
	if (!is_campaign && variant && (variant->rule_flags & k_variant_teams_flag))
	{
		qsort(players, player_count, sizeof(long), session_lobby_player_compare_team);
	}

	/* Refresh the countdown even before the lobby knows which pane to show. */
	close_settings_screens();
	update_countdown(leads_party);
	if (lobby_mode != NONE)
	{
		session_lobby_screen_update_pane(this);
		session_lobby_screen_update_leader_buttons(this);
		session_lobby_screen_update_help_text(this, leads_party, variant);
		session_lobby_screen_update_status_text(this, leads_party);
		update_privacy_text();
		if (is_campaign)
		{
			session_lobby_screen_update_campaign_info(this);
		}
		else
		{
			session_lobby_screen_update_variant_info(this, variant);
		}
		session_lobby_screen_update_map_image(this);
		update_alone_hint_text();
		session_lobby_screen_update_player_list(this, lobby_mode, variant, players,
			controller_players, player_count);
		session_lobby_clear_leader_in_settings();
		show_matchmaking_status();
	}
	reset_teams_on_game_change(variant);
	c_ui_widget::update_tree();
}
