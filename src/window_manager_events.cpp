// @flags /O1 /Oi /Gr
/* The part of the window manager that reacts to events outside the screens: one handler for each game mode
   opens the pause screen or the online menu. It also tells which windows and dialogs are in use, resets the
   windows, reads the selected player's clan and starts a pending join. The rest is in window_manager.cpp. */

#include "filter_storage.h"
#include "base_definitions.h"
#include "window_channels.h"
#include "globals.h"
#include "ui_widget_base.h"
#include "online_tasks.h"
#include "dialog_screens.h"
#include "ui_definition.h"
#include <xtl.h>
#include <xonline.h>
#include "layout_checks.h"

#include "window_manager_events.h"
#include "window_manager.h"
#include "player_slot_state.h"
#include "game_loop_status.h"
#include "game_loop.h"
#include "online_y_menu_screen.h"
#include "session_lobby.h"
#include "player_slots.h"
#include "online_player_actions.h"
#include "record_pool.h"
#include "online_teams.h"
#include "main_menu_music.h"
#include "cutscene_state.h"
#include "simulation_world_and_updates.h"
#include "ui_drawing_and_resources.h"
#include "menu_screens.h"
#include "mp_pause_game.h"

#define WINDOW_IN_USE(window) window_channel_has_screen(window)

/* Screens 7 and 8 are the choice and OK dialogs in dialog_screens.cpp. Screen 0xf0 also counts. */
enum
{
	k_choice_dialog_screen_id = 7,
	k_ok_dialog_screen_id = 8,
	k_dialog_screen_id_f0 = 0xf0
};
CHECK_OFFSET(c_dialog_screen, dialog_id, 0x610);

/* Multi-window channels have one window per controller plus the shared window. Channel 6 is the background. */
enum
{
	k_window_channel_window_count = 5,
	_window_channel_default = 6
};

/* Dialogs on channel 1 that block a pending map change until closed; 0x23 and 0x38 are shown in window_manager.cpp. */
enum
{
	k_blocking_dialog_count = 3,
	_dialog_online_service_unreachable = 0x23,
	_dialog_online_general_failure = 0x38
};

/* Matchmaking stages from session_matchmaking_get_stage (session_lobby.cpp). */
enum
{
	_matchmaking_stage_registering_match = 6,
	_matchmaking_stage_starting_match = 7
};

/* Mode argument for player_slot_find_signed_in (player_slots.h). */
enum
{
	_player_slot_find_any = 0,
	_player_slot_find_non_guest = 1
};

/* g_window_manager.pending_join_type and mode values for online_friend_join_with_mode (online_player_actions.cpp). */
enum
{
	_pending_join_none = 0,
	_pending_join_selected = 1,
	_pending_join_bring_squad = 3,
	_friend_join_mode_bring_squad = 2,
	_friend_join_mode_choose_leader = 3
};

/* Main menu and press start screen IDs (main_menu.cpp, start_prompt_screen.cpp) and focus delay. */
enum
{
	_screen_id_top_menu = 6,
	_screen_id_press_start = 9,
	k_main_menu_away_delay_ms = 200
};

/* Status values from online_task_poll and online_get_logon_status (online_tasks.cpp), and clan buffer capacities (online_teams.cpp). */
enum
{
	_online_task_status_started = 0,
	_online_task_status_results_available = 1,
	_online_task_status_finished = 2,
	k_maximum_enumerated_teams = 8,
	k_maximum_enumerated_team_members = 100,
	_online_logon_status_in_progress = 0,
	_online_logon_status_connected = 1
};

/* Sound slot passed to ui_play_sound when an action is not allowed (ui_drawing_and_resources.cpp). */
enum
{
	_ui_sound_denied = 2
};

/* Tells whether a channel's window has a screen or one coming. A single window is found at index 4 only. */
// @retail 0x1490ec
bool window_manager_channel_window_in_use(long channel, long index)
{
	bool channel_slot_busy = false;

	switch (channel)
	{
	case _window_channel_priority_dialog:
		channel_slot_busy = index == k_window_channel_shared_window && WINDOW_IN_USE(&g_window_manager.window_0);
		break;
	case _window_channel_dialog:
		channel_slot_busy = WINDOW_IN_USE(&g_window_manager.windows_1[index]);
		break;
	case _window_channel_2:
		channel_slot_busy = index == k_window_channel_shared_window && WINDOW_IN_USE(&g_window_manager.window_2);
		break;
	case _window_channel_3:
		channel_slot_busy = WINDOW_IN_USE(&g_window_manager.windows_3[index]);
		break;
	case _window_channel_online_menu:
		channel_slot_busy = index == k_window_channel_shared_window && WINDOW_IN_USE(&g_window_manager.window_4);
		break;
	case _window_channel_menu:
		channel_slot_busy = WINDOW_IN_USE(&g_window_manager.windows_5[index]);
		break;
	default:
		channel_slot_busy = index == k_window_channel_shared_window && WINDOW_IN_USE(&g_window_manager.default_window);
		break;
	}
	return channel_slot_busy;
}

/* Tells whether any window of a channel has a screen or one coming. Channel 6 is the default window. */
// @retail 0x14917c
bool window_manager_channel_in_use(long channel)
{
	bool result = false;

	for (long index = 0; index < k_window_channel_window_count && !result; index++)
	{
		switch (channel)
		{
		case _window_channel_priority_dialog:
			result = WINDOW_IN_USE(&g_window_manager.window_0);
			index = k_window_channel_window_count;
			break;
		case _window_channel_dialog:
			result = WINDOW_IN_USE(&g_window_manager.windows_1[index]);
			break;
		case _window_channel_2:
			result = WINDOW_IN_USE(&g_window_manager.window_2);
			index = k_window_channel_window_count;
			break;
		case _window_channel_3:
			result = WINDOW_IN_USE(&g_window_manager.windows_3[index]);
			break;
		case _window_channel_online_menu:
			result = WINDOW_IN_USE(&g_window_manager.window_4);
			index = k_window_channel_window_count;
			break;
		case _window_channel_menu:
			result = WINDOW_IN_USE(&g_window_manager.windows_5[index]);
			break;
		case _window_channel_default:
			result = WINDOW_IN_USE(&g_window_manager.default_window);
			index = k_window_channel_window_count;
			break;
		}
	}
	return result;
}

/* Tells whether any window of any channel has a screen or one coming. */
// window_manager_has_any_screen tests the same windows at a separate retail entry point.
// @retail 0x149227
bool window_manager_any_window_in_use(void)
{
	if (window_manager_channel_in_use(_window_channel_priority_dialog) || window_manager_channel_in_use(_window_channel_dialog) || window_manager_channel_in_use(_window_channel_3) ||
		window_manager_channel_in_use(_window_channel_menu) || window_manager_channel_in_use(_window_channel_default) || window_manager_channel_in_use(_window_channel_online_menu) ||
		window_manager_channel_in_use(_window_channel_2))
	{
		return true;
	}
	return false;
}

// @retail 0x149278
bool screen_is_dialog(c_ui_screen *screen)
{
	bool result = false;

	if (screen)
	{
		long screen_id = screen->screen_id;

		if (screen_id >= k_choice_dialog_screen_id && (screen_id <= k_ok_dialog_screen_id || screen_id == k_dialog_screen_id_f0))
		{
			result = true;
		}
	}
	return result;
}

/* Tells whether a window of a channel shows a dialog or has one coming. */
// @retail 0x149296
bool window_manager_channel_has_dialog(long channel)
{
	bool result = false;

	for (long index = 0; index < k_window_channel_window_count; index++)
	{
		c_window_channel *window = window_manager_get_channel_window(channel, index);

		if (window && (screen_is_dialog(window->current) || screen_is_dialog(window->next)))
		{
			result = true;
			break;
		}
	}
	return result;
}

/* Tells whether a window shows the dialog with this ID or has it coming. */
// @retail 0x1492d6
bool window_manager_window_has_dialog(long channel, long index, long dialog_id)
{
	bool result = false;
	c_window_channel *window = window_manager_get_channel_window(channel, index);

	if (window)
	{
		c_ui_screen *current = window->current;
		c_ui_screen *next = window->next;

		if (screen_is_dialog(current) && ((c_dialog_screen *)current)->dialog_id == dialog_id)
		{
			result = true;
		}
		if (screen_is_dialog(next) && ((c_dialog_screen *)next)->dialog_id == dialog_id)
		{
			result = true;
		}
	}
	return result;
}

/* Tells whether channel 1's shared window has one of three dialogs that report a lost or failed connection.
   A pending map change waits until they are closed. */
// @retail 0x149318
bool window_manager_has_listed_dialog(void)
{
	long dialog_ids[k_blocking_dialog_count] = { 0x3a, _dialog_online_service_unreachable, _dialog_online_general_failure };
	bool result = false;

	for (dword i = 0; i < sizeof(dialog_ids) / sizeof(dialog_ids[0]); i++)
	{
		if (window_manager_window_has_dialog(_window_channel_dialog, k_window_channel_shared_window, dialog_ids[i]))
		{
			result = true;
		}
	}
	return result;
}

/* Opens a user's online menu in channel 4's window. */
// @retail 0x1496c7
void window_manager_online_menu_open(long user_index)
{
	s_screen_parameters parameters;

	parameters.field_c = 0;
	screen_parameters_initialize((s_screen_parameters *)&parameters, k_screen_skips_history_flag | k_screen_clears_history_flag, 0, 1 << user_index, _window_channel_online_menu, k_window_channel_shared_window, (long)online_y_menu_open);
	parameters.load(&parameters);
}

/* Y opens the online menu for a connected user who is not a guest when channels 0 through 4 are empty,
   matchmaking is not registering or starting a match, and no screen transition is running. */
// @retail 0x1494af
void window_manager_handle_main_menu_event(s_widget_event const *event)
{
	if (event->type == _widget_event_button && event->param == _gamepad_button_y && online_is_logged_on() && TEST_FIELD_BIT(g_player_slots[event->controller_index].is_live_user) &&
		!player_slot_is_guest(event->controller_index) && !window_manager_channel_in_use(_window_channel_online_menu) && !window_manager_channel_in_use(_window_channel_2) &&
		!window_manager_channel_in_use(_window_channel_priority_dialog) && !window_manager_channel_in_use(_window_channel_dialog) && !window_manager_channel_in_use(_window_channel_3) &&
		session_matchmaking_get_stage() != _matchmaking_stage_registering_match && session_matchmaking_get_stage() != _matchmaking_stage_starting_match && !g_filter_storage.state.changed)
	{
		window_manager_online_menu_open(event->controller_index);
	}
}

/* Opens a screen in channel 3's shared window. */
// @retail 0x149ef3
c_ui_screen *window_manager_open_channel_3_screen(word user_flags, long load)
{
	s_screen_parameters parameters;

	parameters.field_c = 0;
	screen_parameters_initialize((s_screen_parameters *)&parameters, 0, 0, user_flags, _window_channel_3, k_window_channel_shared_window, load);
	return parameters.load(&parameters);
}

/* Opens a screen in channel 5's shared window. */
// @retail 0x149f1e
c_ui_screen *window_manager_open_channel_5_screen(short user_flags, long load)
{
	s_screen_parameters parameters;

	parameters.field_c = 0;
	screen_parameters_initialize((s_screen_parameters *)&parameters, 0, 0, user_flags, _window_channel_menu, k_window_channel_shared_window, load);
	return parameters.load(&parameters);
}

/* Starts the pending join for the first signed in user. It is dropped if nobody is logged on. */
// @retail 0x14a08f
void window_manager_send_pending_join(void)
{
	long join_type = g_window_manager.pending_join_type;

	if (g_window_manager.pending_join_type)
	{
		if (online_is_logged_on())
		{
			long user_index = player_slot_find_signed_in(_player_slot_find_any);

			if (user_index != NONE)
			{
				if (join_type == _pending_join_selected)
				{
					online_friend_join_selected(user_index);
				}
				else
				{
					if (join_type == _pending_join_bring_squad)
					{
						online_friend_join_with_mode(user_index, _friend_join_mode_bring_squad);
					}
					else
					{
						online_friend_join_with_mode(user_index, _friend_join_mode_choose_leader);
					}
				}
			}
		}
		g_window_manager.pending_join_type = _pending_join_none;
	}
}

/* Outside the main menu, opening the online menu requires a connected online user who is not a guest.
   Channels 0 through 4 must be empty, channel 5 must be in use and the UI must accept this user's input. */
// @retail 0x14a0d7
bool window_manager_online_menu_can_open(long user_index)
{
	if (online_is_logged_on() && TEST_FIELD_BIT(g_player_slots[user_index].is_live_user) && !player_slot_is_guest(user_index) &&
		!window_manager_channel_in_use(_window_channel_online_menu) && !window_manager_channel_in_use(_window_channel_2) && !window_manager_channel_in_use(_window_channel_priority_dialog) &&
		!window_manager_channel_in_use(_window_channel_dialog) && !window_manager_channel_in_use(_window_channel_3) && window_manager_channel_in_use(_window_channel_menu) &&
		window_manager_can_accept_input(user_index))
	{
		return true;
	}
	return false;
}

// @retail 0x14a152
void window_manager_reset_all_windows(void)
{
	c_window_channel *window = &g_window_manager.default_window;

	window->dispose();
	for (long index = 0; index < k_window_channel_window_count; index++)
	{
		g_window_manager.windows_5[index].reset();
		window = &g_window_manager.windows_3[index];
		window->reset();
		window = &g_window_manager.windows_1[index];
		window->reset();
		if (index == k_window_channel_shared_window)
		{
			window = &g_window_manager.window_0;
			window->dispose();
			window = &g_window_manager.window_4;
			window->dispose();
			window = &g_window_manager.window_2;
			window->dispose();
		}
	}
}

/* Keeps channel 1 dialogs and channel 5 menus. All other windows close, including the background. */
// @retail 0x14a1c3
void window_manager_reset_windows_except_channels_1_and_5(void)
{
	c_window_channel *window = &g_window_manager.default_window;

	window->dispose();
	for (long index = 0; index < k_window_channel_window_count; index++)
	{
		g_window_manager.windows_3[index].reset();
		if (index == k_window_channel_shared_window)
		{
			window = &g_window_manager.window_0;
			window->dispose();
			window = &g_window_manager.window_4;
			window->dispose();
			window = &g_window_manager.window_2;
			window->dispose();
		}
	}
}

/* Starts the closing animation of channel 2's screen. */
// @retail 0x14935c
void window_manager_window_2_start_animation(void)
{
	window_channel_close_current_screen(&g_window_manager.window_2);
}

/* Tells whether the game is at the main menu: the focused screen of channel 5 is the main menu or the
   press start screen. */
// @retail 0x14a224
bool window_manager_main_menu_focused(void)
{
	bool result = false;

	if (game_loop_running() && g_current_game->game_type == _game_loop_state_main_menu)
	{
		long screen = window_manager_focused_screen_id();

		if (screen == _screen_id_top_menu || screen == _screen_id_press_start)
		{
			result = true;
		}
	}
	return result;
}

#if !GAME_BUILD // The PC version keeps this in the window manager (globals.h).
extern dword g_window_manager_time_ms;
#endif

/* Tells whether the main menu has been out of focus for at least 200 milliseconds. */
// @retail 0x14a250
long window_manager_away_from_main_menu(void)
{
	if (!window_manager_main_menu_focused() && g_window_manager_time_ms - g_window_manager.last_menu_focus_time >= k_main_menu_away_delay_ms)
	{
		return true;
	}
	return false;
}

void online_team_get_details(long task_index, XUID const *team, XONLINE_TEAM *details);
void online_team_member_get_details(long task_index, XUID const *member_user_id, XONLINE_TEAM_MEMBER *member);

/* Once the selected player's clans are listed, reads the details of the first one and starts listing its
   members. */
// @retail 0x1495aa
void window_manager_update_team_task(void)
{
	if (g_window_manager.team_task != NONE)
	{
		long status = online_task_poll(g_window_manager.team_task);
		bool finished = status != _online_task_status_started;

		if (status > _online_task_status_started && status <= _online_task_status_finished)
		{
			XUID teams[k_maximum_enumerated_teams];
			DWORD count = k_maximum_enumerated_teams;

			online_teams_enumerate_get_results(g_window_manager.team_task, &count, teams);
			if ((long)count > 0)
			{
				long controller_index = player_slot_find_signed_in(_player_slot_find_non_guest);

				if (controller_index >= 0 && controller_index < k_player_slot_count)
				{
					online_team_get_details(g_window_manager.team_task, &teams[0], (XONLINE_TEAM *)&g_window_manager.team_details);
					g_window_manager.team_members_task = online_team_members_enumerate(controller_index, &teams[0]);
				}
			}
		}

		if (finished)
		{
			online_task_close(g_window_manager.team_task);
			g_window_manager.team_task = NONE;
		}
	}
}

/* Once the clan members are listed, the selected player's ID identifies the membership to read. */
// @retail 0x14963e
void window_manager_update_team_members_task(void)
{
	if (g_window_manager.team_members_task != NONE)
	{
		long status = online_task_poll(g_window_manager.team_members_task);
		bool finished = status != _online_task_status_started && status != _online_task_status_results_available;

		switch (status)
		{
		case _online_task_status_finished:
		{
			XUID const *xuid = NULL;
			XUID members[k_maximum_enumerated_team_members];
			DWORD count;

			switch (g_window_manager.target_player.type)
			{
			case _target_player_user:
				xuid = (XUID const *)&g_window_manager.target_player.xuid;
				break;
			case _target_player_friend:
				xuid = (XUID const *)&g_window_manager.target_player.xuid;
				break;
			}
			count = k_maximum_enumerated_team_members;
			online_team_members_enumerate_get_results(g_window_manager.team_members_task, &count, members);
			online_team_member_get_details(g_window_manager.team_members_task, xuid, (XONLINE_TEAM_MEMBER *)&g_window_manager.team_member_details);
			break;
		}
		}

		if (finished)
		{
			online_task_close(g_window_manager.team_members_task);
			g_window_manager.team_members_task = NONE;
		}
	}
}

struct s_main_menu_music;

// @retail 0x14a217
bool window_manager_main_menu_music_silence_done(void)
{
	return main_menu_music_silence_done((s_main_menu_music *)&g_window_manager.main_menu_music);
}

/* Reports a failed logon. While the logon is in progress or connected, updates the clan lookups. */
// @retail 0x149570
void window_manager_update_online(void)
{
	long status;

	if (online_get_logon_status(&status))
	{
		bool logon_active = status == _online_logon_status_in_progress || status == _online_logon_status_connected;
		dialog_show_online_logon_error(status, false);
		if (logon_active)
		{
			window_manager_update_team_task();
			window_manager_update_team_members_task();
		}
	}
}

/* For a controller with a session user, Start plays a sound if any screen is current or pending.
   Otherwise it opens the shared pause screen unless a cutscene is playing. If the online menu can open,
   Y clears all channel 5 windows and opens it. */
// @retail 0x149366
void window_manager_handle_campaign_event(s_widget_event const *event)
{
	if (event->type == _widget_event_button)
	{
		switch (event->param)
		{
		case _gamepad_button_start:
		{
			long user = event->controller_index;

			if (((s_player_slot_view *)&g_player_slots[user])->session_user_index != NONE)
			{
				if (window_manager_has_any_screen())
				{
					ui_play_sound(_ui_sound_denied);
				}
				else if (!cutscene_is_playing())
				{
					window_manager_open_channel_5_screen(1 << user, (long)campaign_pause_screen_create);
				}
			}
			break;
		}
		case _gamepad_button_y:
			if (window_manager_online_menu_can_open(event->controller_index))
			{
				for (long i = 0; i < k_window_channel_window_count; i++)
				{
					c_window_channel *window = &g_window_manager.windows_5[i];
					window->dispose();
				}
				window_manager_online_menu_open(event->controller_index);
			}
			break;
		}
	}
}

/* Start uses the campaign's session user and window checks, then checks whether the simulation is waiting
   to run in place of the cutscene check. It opens the pause screen in the user's own window. Y works as in
   the campaign. */
// @retail 0x1493ef
void window_manager_handle_multiplayer_event(s_widget_event const *event)
{
	if (event->type == _widget_event_button)
	{
		switch (event->param)
		{
		case _gamepad_button_start:
		{
			long user = event->controller_index;

			if (((s_player_slot_view *)&g_player_slots[user])->session_user_index != NONE)
			{
				if (window_manager_has_any_screen())
				{
					ui_play_sound(_ui_sound_denied);
				}
				else if (!simulation_is_waiting_to_run())
				{
					long window_slot = controller_get_window_index(user);

					if (window_slot >= 0 && window_slot <= k_player_slot_count - 1)
					{
						s_screen_parameters parameters;

						parameters.field_c = 0;
						screen_parameters_initialize((s_screen_parameters *)&parameters, 0, 0, 1 << user, _window_channel_menu, window_slot, (long)mp_pause_game_open);
						parameters.load(&parameters);
					}
				}
			}
			break;
		}
		case _gamepad_button_y:
			if (window_manager_online_menu_can_open(event->controller_index))
			{
				for (long i = 0; i < k_window_channel_window_count; i++)
				{
					c_window_channel *window = &g_window_manager.windows_5[i];
					window->dispose();
				}
				window_manager_online_menu_open(event->controller_index);
			}
			break;
		}
	}
}

// @retail 0x14954a
void window_manager_handle_event(s_widget_event const *event)
{
	switch (g_window_manager.shell_mode)
	{
	case _shell_mode_campaign:
		window_manager_handle_campaign_event(event);
		break;
	case _shell_mode_multiplayer:
		window_manager_handle_multiplayer_event(event);
		break;
	case _shell_mode_main_menu:
		window_manager_handle_main_menu_event(event);
		break;
	}
}
