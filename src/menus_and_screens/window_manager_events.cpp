// @flags /O1 /Oi /Gr
/* Handles presses of the Start and Y buttons that no screen has handled. Each game mode has its own pause and
   online menu rules. Begin with window_manager_handle_event at the end of this file.
   A channel holds the windows for one kind of screen, such as menus or dialogs (e_window_channel).
   This file also checks and resets windows, tests main menu focus and music silence,
   reports logon failures, looks up the selected player's clan and tries pending joins.
   See window_manager.cpp for the main update, input dispatch and drawing. */

#include "screen_transition.h"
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
#include "online_y_menu_screen.h"
#include "session_lobby.h"
#include "player_slots.h"
#include "online_player_actions.h"
#include "record_pool.h"
#include "online_teams.h"
#include "online_clan_name_cache.h"
#include "main_menu_music.h"
#include "cutscene_state.h"
#include "simulation_world_and_updates.h"
#include "ui_drawing_and_resources.h"
#include "menu_screens.h"
#include "mp_pause_game.h"
#include "game_loop.h"
#include "screen_ids.h"
#include "window_manager_variables.h"

/* A window is in use while it has a current or queued screen. */
#define WINDOW_IN_USE(window) channel_window_has_screen(window)

CHECK_OFFSET(c_dialog_screen, dialog_id, 0x610);

/* Returns true if the window has a current or queued screen. A channel with only one window uses
   k_window_channel_shared_window. The background and any unknown channel test the background window
   only at that shared index and return false at every other index. */
// @retail 0x1490ec
bool window_manager_channel_window_in_use(long channel, long index)
{
	bool channel_slot_busy = false;

	switch (channel)
	{
	case _window_channel_priority_dialog:
		channel_slot_busy = index == k_window_channel_shared_window &&
			WINDOW_IN_USE(&g_window_manager.priority_dialog_window);
		break;
	case _window_channel_dialog:
		channel_slot_busy = WINDOW_IN_USE(&g_window_manager.dialog_windows[index]);
		break;
	case _window_channel_keyboard:
		channel_slot_busy = index == k_window_channel_shared_window && WINDOW_IN_USE(&g_window_manager.keyboard_window);
		break;
	case _window_channel_submenu:
		channel_slot_busy = WINDOW_IN_USE(&g_window_manager.submenu_windows[index]);
		break;
	case _window_channel_online_menu:
		channel_slot_busy = index == k_window_channel_shared_window &&
			WINDOW_IN_USE(&g_window_manager.online_menu_window);
		break;
	case _window_channel_menu:
		channel_slot_busy = WINDOW_IN_USE(&g_window_manager.menu_windows[index]);
		break;
	default:
		channel_slot_busy = index == k_window_channel_shared_window &&
			WINDOW_IN_USE(&g_window_manager.background_window);
		break;
	}
	return channel_slot_busy;
}

/* Tells whether any window of the channel has a current or queued screen. A channel with only one window ends the walk
   after its first step. An unknown channel returns false. */
// @retail 0x14917c
bool window_manager_channel_in_use(long channel)
{
	bool result = false;

	for (long index = 0; index < k_windows_per_channel && !result; index++)
	{
		switch (channel)
		{
		case _window_channel_priority_dialog:
			result = WINDOW_IN_USE(&g_window_manager.priority_dialog_window);
			index = k_windows_per_channel;
			break;
		case _window_channel_dialog:
			result = WINDOW_IN_USE(&g_window_manager.dialog_windows[index]);
			break;
		case _window_channel_keyboard:
			result = WINDOW_IN_USE(&g_window_manager.keyboard_window);
			index = k_windows_per_channel;
			break;
		case _window_channel_submenu:
			result = WINDOW_IN_USE(&g_window_manager.submenu_windows[index]);
			break;
		case _window_channel_online_menu:
			result = WINDOW_IN_USE(&g_window_manager.online_menu_window);
			index = k_windows_per_channel;
			break;
		case _window_channel_menu:
			result = WINDOW_IN_USE(&g_window_manager.menu_windows[index]);
			break;
		case _window_channel_background:
			result = WINDOW_IN_USE(&g_window_manager.background_window);
			index = k_windows_per_channel;
			break;
		}
	}
	return result;
}

/* Tells whether any window of any channel has a screen or one coming. window_manager_has_any_screen tests the same
   windows; the original has both. */
// @retail 0x149227
bool window_manager_any_window_in_use(void)
{
	if (window_manager_channel_in_use(_window_channel_priority_dialog) ||
		window_manager_channel_in_use(_window_channel_dialog) ||
			window_manager_channel_in_use(_window_channel_submenu) ||
		window_manager_channel_in_use(_window_channel_menu) ||
			window_manager_channel_in_use(_window_channel_background) ||
			window_manager_channel_in_use(_window_channel_online_menu) ||
		window_manager_channel_in_use(_window_channel_keyboard))
	{
		return true;
	}
	return false;
}

/* Tells whether a screen is a dialog with an OK button or two choices. Returns false for null. */
// @retail 0x149278
bool screen_is_dialog(c_ui_screen *screen)
{
	bool result = false;

	if (screen)
	{
		long screen_id = screen->screen_id;

		if (screen_id >= k_choice_dialog_screen_id && (screen_id <= k_ok_dialog_screen_id ||
			screen_id == k_choice_dialog_other_screen_id))
		{
			result = true;
		}
	}
	return result;
}

/* Returns true if any window in the channel has a current or queued OK or two-choice dialog.
   The separate multiple-choice screen does not count. */
// @retail 0x149296
bool window_manager_channel_has_dialog(long channel)
{
	bool result = false;

	for (long index = 0; index < k_windows_per_channel; index++)
	{
		c_channel_window *window = window_manager_get_channel_window(channel, index);

		if (window && (screen_is_dialog(window->current) || screen_is_dialog(window->next)))
		{
			result = true;
			break;
		}
	}
	return result;
}

/* Returns true if the current or queued screen in this window is a dialog with this ID. */
// @retail 0x1492d6
bool window_manager_window_has_dialog(long channel, long index, long dialog_id)
{
	bool result = false;
	c_channel_window *window = window_manager_get_channel_window(channel, index);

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

/* Returns true if the shared regular dialog window has one of three connection errors
   current or queued. A pending map change waits while this is true. */
// @retail 0x149318
bool window_manager_has_lost_connection_dialog(void)
{
	long dialog_ids[3] = { _dialog_network_session_lost, _dialog_connection_unavailable,
		_dialog_online_connection_lost };
	bool result = false;

	for (dword i = 0; i < NUMBEROF(dialog_ids); i++)
	{
		if (window_manager_window_has_dialog(_window_channel_dialog, k_window_channel_shared_window, dialog_ids[i]))
		{
			result = true;
		}
	}
	return result;
}

/* Tries to queue the shared online menu for this controller's user. */
// @retail 0x1496c7
void window_manager_online_menu_open(long controller_index)
{
	s_screen_parameters parameters;

	parameters.unused0c = 0;
	screen_parameters_initialize(&parameters,
		k_screen_skips_history_flag | k_screen_clears_history_flag, 0, 1 << controller_index, _window_channel_online_menu,
		k_window_channel_shared_window, (long)online_y_menu_open);
	parameters.load(&parameters);
}

/* In the main menu, Y requests the online menu for a connected Xbox Live user who is not a guest.
   Only menus and the background may have current or queued screens. A screen transition
   or a match ready to start or starting blocks Y. */
// @retail 0x1494af
void window_manager_handle_main_menu_event(s_widget_event const *event)
{
	if (event->type == _widget_event_button && event->param == _gamepad_button_y && online_is_logged_on() &&
		TEST_FIELD_BIT(g_player_slots[event->controller_index].live) &&
		!player_slot_is_guest(event->controller_index) && !window_manager_channel_in_use(_window_channel_online_menu) &&
			!window_manager_channel_in_use(_window_channel_keyboard) &&
		!window_manager_channel_in_use(_window_channel_priority_dialog) &&
			!window_manager_channel_in_use(_window_channel_dialog) &&
			!window_manager_channel_in_use(_window_channel_submenu) &&
		session_matchmaking_get_stage() != _matchmaking_stage_match_ready &&
			session_matchmaking_get_stage() != _matchmaking_stage_starting && !g_screen_transition.state.running)
	{
		window_manager_online_menu_open(event->controller_index);
	}
}

/* Opens a shared submenu for these controllers and returns the screen loader's result. */
// @retail 0x149ef3
c_ui_screen *window_manager_open_submenu_screen(word user_flags, long load)
{
	s_screen_parameters parameters;

	parameters.unused0c = 0;
	screen_parameters_initialize(&parameters, 0, 0, user_flags, _window_channel_submenu,
		k_window_channel_shared_window, load);
	return parameters.load(&parameters);
}

/* Opens a shared menu for these controllers and returns the screen loader's result. */
// @retail 0x149f1e
c_ui_screen *window_manager_open_menu_screen(short user_flags, long load)
{
	s_screen_parameters parameters;

	parameters.unused0c = 0;
	screen_parameters_initialize(&parameters, 0, 0, user_flags, _window_channel_menu,
		k_window_channel_shared_window, load);
	return parameters.load(&parameters);
}

/* Resumes the friend join requested during play with the first signed-in controller.
   For _pending_join_leave_squad, online_friend_join_game has already left the squad. That join resumes with
   _friend_join_choose_leader, which asks for a successor only if this machine leads a squad of several machines.
   Clears the request even if offline or no controller is signed in. */
// @retail 0x14a08f
void window_manager_send_pending_join(void)
{
	long join_type = g_window_manager.pending_join_type;

	if (g_window_manager.pending_join_type)
	{
		if (online_is_logged_on())
		{
			long controller_index = player_slot_find_signed_in(_signed_in_player_any);

			if (controller_index != NONE)
			{
				if (join_type == _pending_join_alone)
				{
					online_friend_join_selected(controller_index);
				}
				else
				{
					if (join_type == _pending_join_bring_squad)
					{
						online_friend_join_with_mode(controller_index, _friend_join_bring_squad);
					}
					else
					{
						online_friend_join_with_mode(controller_index, _friend_join_choose_leader);
					}
				}
			}
		}
		g_window_manager.pending_join_type = _pending_join_none;
	}
}

/* Returns true if Y may request the online menu during play. Y works only from an open menu, such as
   the pause screen, that accepts this controller's input. The controller must belong to a connected
   Xbox Live user who is not a guest.
   The online menu, keyboard, dialogs and submenus must have no current or queued screens. */
// @retail 0x14a0d7
bool window_manager_online_menu_can_open(long controller_index)
{
	if (online_is_logged_on() && TEST_FIELD_BIT(g_player_slots[controller_index].live) &&
		!player_slot_is_guest(controller_index) &&
		!window_manager_channel_in_use(_window_channel_online_menu) &&
			!window_manager_channel_in_use(_window_channel_keyboard) &&
			!window_manager_channel_in_use(_window_channel_priority_dialog) &&
		!window_manager_channel_in_use(_window_channel_dialog) &&
			!window_manager_channel_in_use(_window_channel_submenu) &&
			window_manager_channel_in_use(_window_channel_menu) &&
		window_manager_can_accept_input(controller_index))
	{
		return true;
	}
	return false;
}

/* Frees the screens of all windows at once, including the background.
   reset only calls the window's own dispose, so both calls do the same here. */
// @retail 0x14a152
void window_manager_reset_all_windows(void)
{
	c_channel_window *window = &g_window_manager.background_window;

	window->dispose();
	for (long index = 0; index < k_windows_per_channel; index++)
	{
		g_window_manager.menu_windows[index].reset();
		window = &g_window_manager.submenu_windows[index];
		window->reset();
		window = &g_window_manager.dialog_windows[index];
		window->reset();
		if (index == k_window_channel_shared_window)
		{
			window = &g_window_manager.priority_dialog_window;
			window->dispose();
			window = &g_window_manager.online_menu_window;
			window->dispose();
			window = &g_window_manager.keyboard_window;
			window->dispose();
		}
	}
}

/* Closes the screens of all windows except the menus and the regular dialogs. The priority dialog closes too. */
// @retail 0x14a1c3
void window_manager_reset_windows_except_dialogs_and_menus(void)
{
	c_channel_window *window = &g_window_manager.background_window;

	window->dispose();
	for (long index = 0; index < k_windows_per_channel; index++)
	{
		g_window_manager.submenu_windows[index].reset();
		if (index == k_window_channel_shared_window)
		{
			window = &g_window_manager.priority_dialog_window;
			window->dispose();
			window = &g_window_manager.online_menu_window;
			window->dispose();
			window = &g_window_manager.keyboard_window;
			window->dispose();
		}
	}
}

/* Starts closing the current keyboard. A queued keyboard stays queued. */
// @retail 0x14935c
void window_manager_keyboard_close(void)
{
	channel_window_close_current_screen(&g_window_manager.keyboard_window);
}

/* Returns true if the game is running in main menu mode and Main Menu or Press Start
   has focus in the shared menu window. */
// @retail 0x14a224
bool window_manager_main_menu_focused(void)
{
	bool result = false;

	if (game_loop_running() && g_current_game->game_mode == _game_mode_main_menu)
	{
		long screen = window_manager_focused_screen_id();

		if (screen == _screen_top_menu || screen == _screen_title)
		{
			result = true;
		}
	}
	return result;
}

enum { k_menu_focus_lost_milliseconds = 200 };

/* Returns 1 if neither Main Menu nor Press Start has focus and at least 200 milliseconds of UI time
   have passed since the last focused update. A new map resets the timestamp but keeps the UI clock. */
// @retail 0x14a250
long window_manager_away_from_main_menu(void)
{
	if (!window_manager_main_menu_focused() &&
		g_window_manager_time_ms - g_window_manager.last_menu_focus_time >= k_menu_focus_lost_milliseconds)
	{
		return true;
	}
	return false;
}

void online_team_get_details(long task_index, XUID const *team, XONLINE_TEAM *details);
void online_team_member_get_details(long task_index, XUID const *member_user_id, XONLINE_TEAM_MEMBER *member);

/* Polls the selected player's clan lookup. Xbox Live treats clans as teams, hence the names here.
   A signed-in user who is not a guest is needed to read the first clan's details and request its
   members. The first results close
   the lookup even if no eligible user remains or more results could follow. */
// @retail 0x1495aa
void window_manager_update_team_task(void)
{
	if (g_window_manager.team_task != NONE)
	{
		long status = online_task_poll(g_window_manager.team_task);
		bool close_task = status != _online_task_started;

		if (status > _online_task_started && status <= _online_task_finished)
		{
			XUID teams[k_maximum_clans_of_a_user];
			DWORD count = k_maximum_clans_of_a_user;

			online_teams_enumerate_get_results(g_window_manager.team_task, &count, teams);
			if ((long)count > 0)
			{
				long controller_index = player_slot_find_signed_in(_signed_in_player_not_guest);

				if (controller_index >= 0 && controller_index < k_player_slot_count)
				{
					// The manager stores both Xbox Live records as arrays of words.
					online_team_get_details(g_window_manager.team_task, &teams[0],
						(XONLINE_TEAM *)&g_window_manager.team_details);
					g_window_manager.team_members_task = online_team_members_enumerate(controller_index, &teams[0]);
				}
			}
		}

		if (close_task)
		{
			online_task_close(g_window_manager.team_task);
			g_window_manager.team_task = NONE;
		}
	}
}

/* Waits for the full clan member list, then reads the selected player's details from the finished task
   by Xbox Live user ID (XUID). The list copied to members is not used. Unless the selection remains
   a user or friend, the lookup may dereference a null pointer. */
// @retail 0x14963e
void window_manager_update_team_members_task(void)
{
	if (g_window_manager.team_members_task != NONE)
	{
		long status = online_task_poll(g_window_manager.team_members_task);
		bool close_task = status != _online_task_started && status != _online_task_has_first_results;

		switch (status)
		{
		case _online_task_finished:
		{
			XUID const *xuid = NULL;
			XUID members[k_clan_maximum_members];
			DWORD count;

			switch (g_window_manager.target_player.type)
			{
			case _target_player_user:
				xuid = &g_window_manager.target_player.xuid;
				break;
			case _target_player_friend:
				xuid = &g_window_manager.target_player.xuid;
				break;
			}
			count = k_clan_maximum_members;
			online_team_members_enumerate_get_results(g_window_manager.team_members_task, &count, members);
			online_team_member_get_details(g_window_manager.team_members_task, xuid,
				(XONLINE_TEAM_MEMBER *)&g_window_manager.team_member_details);
			break;
		}
		}

		if (close_task)
		{
			online_task_close(g_window_manager.team_members_task);
			g_window_manager.team_members_task = NONE;
		}
	}
}

struct s_main_menu_music;

/* Returns true once the menu music has been silent long enough. The campaign loading screen waits for this
   before it starts the map. Music must be disabled, the loop index must be NONE and more than the
   silence interval must pass since the stop tick. The cast gives access to that tick, which follows
   s_window_manager_music and is zero before the first stop request. */
// @retail 0x14a217
bool window_manager_main_menu_music_silence_done(void)
{
	return main_menu_music_silence_done((s_main_menu_music *)&g_window_manager.main_menu_music);
}

/* Reports a failed logon and leaves the party and match sessions.
   Updates the clan lookups while connecting or connected. */
// @retail 0x149570
void window_manager_update_online(void)
{
	long status;

	if (online_get_logon_status(&status))
	{
		bool update_clan_lookups = status == _online_logon_in_progress || status == _online_logon_connected;
		dialog_show_online_logon_error(status, false);
		if (update_clan_lookups)
		{
			window_manager_update_team_task();
			window_manager_update_team_members_task();
		}
	}
}

/* In the campaign, Start requests the shared pause screen for a session user unless
   a screen is current or queued or a cutscene is playing. If allowed, Y closes all menus
   before requesting the online menu. They stay closed if allocation fails. */
// @retail 0x149366
void window_manager_handle_campaign_event(s_widget_event const *event)
{
	if (event->type == _widget_event_button)
	{
		switch (event->param)
		{
		case _gamepad_button_start:
		{
			long controller_index = event->controller_index;
			// s_player_slot_view reads the session user index as a long. In g_player_slots it starts a byte array.
			if (((s_player_slot_view *)g_player_slots)[controller_index].session_user_index != NONE)
			{
				if (window_manager_has_any_screen())
				{
					ui_play_sound(_ui_sound_error);
				}
				else if (!cutscene_is_playing())
				{
					window_manager_open_menu_screen(1 << controller_index, (long)campaign_pause_screen_create);
				}
			}
			break;
		}
		case _gamepad_button_y:
			if (window_manager_online_menu_can_open(event->controller_index))
			{
				for (long i = 0; i < k_windows_per_channel; i++)
				{
					c_channel_window *window = &g_window_manager.menu_windows[i];
					window->dispose();
				}
				window_manager_online_menu_open(event->controller_index);
			}
			break;
		}
	}
}

/* In multiplayer, Start requests the pause screen in the controller's own window if the controller
   has a user in the network session. A current or queued screen anywhere or a simulation waiting
   to run blocks Start. Y works as in the campaign. */
// @retail 0x1493ef
void window_manager_handle_multiplayer_event(s_widget_event const *event)
{
	if (event->type == _widget_event_button)
	{
		switch (event->param)
		{
		case _gamepad_button_start:
		{
			long controller_index = event->controller_index;
			// s_player_slot_view reads the session user index as a long. In g_player_slots it starts a byte array.
			if (((s_player_slot_view *)g_player_slots)[controller_index].session_user_index != NONE)
			{
				if (window_manager_has_any_screen())
				{
					ui_play_sound(_ui_sound_error);
				}
				else if (!simulation_is_waiting_to_run())
				{
					long own_window = controller_get_window_index(controller_index);
					if (own_window >= 0 && own_window <= k_player_slot_count - 1)
					{
						s_screen_parameters parameters;
						parameters.unused0c = 0;
						screen_parameters_initialize(&parameters, 0, 0, 1 << controller_index,
							_window_channel_menu, own_window, (long)mp_pause_game_open);
						parameters.load(&parameters);
					}
				}
			}
			break;
		}
		case _gamepad_button_y:
			if (window_manager_online_menu_can_open(event->controller_index))
			{
				for (long i = 0; i < k_windows_per_channel; i++)
				{
					c_channel_window *window = &g_window_manager.menu_windows[i];
					window->dispose();
				}
				window_manager_online_menu_open(event->controller_index);
			}
			break;
		}
	}
}

/* Sends unhandled events to the campaign, multiplayer or main menu handler.
   The type of the loaded map (map_type, an e_map_type) decides which.
   While a movie is open, all events come here without going to the screens first. */
// @retail 0x14954a
void window_manager_handle_event(s_widget_event const *event)
{
	switch (g_window_manager.map_type)
	{
	case _map_type_campaign:
		window_manager_handle_campaign_event(event);
		break;
	case _map_type_multiplayer:
		window_manager_handle_multiplayer_event(event);
		break;
	case _map_type_main_menu:
		window_manager_handle_main_menu_event(event);
		break;
	}
}
