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

c_window_channel *window_manager_get_channel_window(long channel, long index);
void window_channel_close_current_screen(c_window_channel *channel);

#define WINDOW_IN_USE(window) window_channel_has_screen(window)

bool player_slot_is_guest(long player);
bool __stdcall window_manager_can_accept_input(long user_index);
bool game_loop_running();
long window_manager_focused_screen_id();
c_ui_screen *__stdcall online_y_menu_open(s_screen_parameters *request);
long session_matchmaking_get_stage(void);
long player_slot_find_signed_in(long mode);
void __stdcall online_friend_join_selected(long user_index);
void __stdcall online_friend_join_with_mode(long user_index, long type);

/* Screens 7 and 8 are the choice and OK dialogs in dialog_screens.cpp. Screen 0xf0 also counts. */
enum
{
	k_choice_dialog_screen_id = 7,
	k_ok_dialog_screen_id = 8,
	k_dialog_screen_id_f0 = 0xf0
};
typedef char assert_dialog_screen_dialog_id[(offsetof(c_dialog_screen, dialog_id) == 0x610) ? 1 : -1];

/* Tells whether a channel's window has a screen or one coming. A single window is found at index 4 only. */
// @retail 0x1490ec
bool window_manager_channel_window_in_use(long channel, long index)
{
	bool channel_slot_busy = false;

	switch (channel)
	{
	case 0:
		channel_slot_busy = index == 4 && WINDOW_IN_USE(&g_window_manager.window_0);
		break;
	case 1:
		channel_slot_busy = WINDOW_IN_USE(&g_window_manager.windows_1[index]);
		break;
	case 2:
		channel_slot_busy = index == 4 && WINDOW_IN_USE(&g_window_manager.window_2);
		break;
	case 3:
		channel_slot_busy = WINDOW_IN_USE(&g_window_manager.windows_3[index]);
		break;
	case 4:
		channel_slot_busy = index == 4 && WINDOW_IN_USE(&g_window_manager.window_4);
		break;
	case 5:
		channel_slot_busy = WINDOW_IN_USE(&g_window_manager.windows_5[index]);
		break;
	default:
		channel_slot_busy = index == 4 && WINDOW_IN_USE(&g_window_manager.default_window);
		break;
	}
	return channel_slot_busy;
}

/* Tells whether any window of a channel has a screen or one coming. Channel 6 is the default window. */
// @retail 0x14917c
bool window_manager_channel_in_use(long channel)
{
	bool result = false;

	for (long index = 0; index < 5 && !result; index++)
	{
		switch (channel)
		{
		case 0:
			result = WINDOW_IN_USE(&g_window_manager.window_0);
			index = 5;
			break;
		case 1:
			result = WINDOW_IN_USE(&g_window_manager.windows_1[index]);
			break;
		case 2:
			result = WINDOW_IN_USE(&g_window_manager.window_2);
			index = 5;
			break;
		case 3:
			result = WINDOW_IN_USE(&g_window_manager.windows_3[index]);
			break;
		case 4:
			result = WINDOW_IN_USE(&g_window_manager.window_4);
			index = 5;
			break;
		case 5:
			result = WINDOW_IN_USE(&g_window_manager.windows_5[index]);
			break;
		case 6:
			result = WINDOW_IN_USE(&g_window_manager.default_window);
			index = 5;
			break;
		}
	}
	return result;
}

/* Tells whether any window of any channel has a screen or one coming. */
// @retail 0x149227
bool window_manager_any_window_in_use(void)
{
	if (window_manager_channel_in_use(0) || window_manager_channel_in_use(1) || window_manager_channel_in_use(3) ||
		window_manager_channel_in_use(5) || window_manager_channel_in_use(6) || window_manager_channel_in_use(4) ||
		window_manager_channel_in_use(2))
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

	for (long index = 0; index < 5; index++)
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
	long dialog_ids[3] = { 0x3a, 0x23, 0x38 };
	bool result = false;

	for (dword i = 0; i < sizeof(dialog_ids) / sizeof(dialog_ids[0]); i++)
	{
		if (window_manager_window_has_dialog(1, 4, dialog_ids[i]))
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
	screen_parameters_initialize((s_message *)&parameters, 6, 0, 1 << user_index, 4, 4, (long)online_y_menu_open);
	parameters.load(&parameters);
}

/* For a button press (type 5), param identifies the button. Button 3 opens the online menu for a
   connected user who is not a guest. Channels 0 through 4 must be empty, matchmaking must be outside
   stages 6 and 7, and no screen transition may be running. */
// @retail 0x1494af
void window_manager_handle_main_menu_event(s_event const *event)
{
	if (event->type == 5 && event->param == 3 && online_is_logged_on() && TEST_FIELD_BIT(g_player_slots[event->controller_index].is_live_user) &&
		!player_slot_is_guest(event->controller_index) && !window_manager_channel_in_use(4) && !window_manager_channel_in_use(2) &&
		!window_manager_channel_in_use(0) && !window_manager_channel_in_use(1) && !window_manager_channel_in_use(3) &&
		session_matchmaking_get_stage() != 6 && session_matchmaking_get_stage() != 7 && !g_filter_storage.state.changed)
	{
		window_manager_online_menu_open(event->controller_index);
	}
}

// @retail 0x149ef3
c_ui_screen *window_manager_open_channel_3_screen(word user_flags, long load)
{
	s_screen_parameters parameters;

	parameters.field_c = 0;
	screen_parameters_initialize((s_message *)&parameters, 0, 0, user_flags, 3, 4, load);
	return parameters.load(&parameters);
}

// @retail 0x149f1e
c_ui_screen *window_manager_open_channel_5_screen(short user_flags, long load)
{
	s_screen_parameters parameters;

	parameters.field_c = 0;
	screen_parameters_initialize((s_message *)&parameters, 0, 0, user_flags, 5, 4, load);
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
			long user_index = player_slot_find_signed_in(0);

			if (user_index != NONE)
			{
				if (join_type == 1)
				{
					online_friend_join_selected(user_index);
				}
				else
				{
					if (join_type == 3)
					{
						online_friend_join_with_mode(user_index, 2);
					}
					else
					{
						online_friend_join_with_mode(user_index, 3);
					}
				}
			}
		}
		g_window_manager.pending_join_type = 0;
	}
}

/* Outside the main menu, button 3 requires a connected online user who is not a guest.
   Channels 0 through 4 must be empty, channel 5 must be in use and the UI must accept this user's input. */
// @retail 0x14a0d7
bool window_manager_online_menu_can_open(long user_index)
{
	if (online_is_logged_on() && TEST_FIELD_BIT(g_player_slots[user_index].is_live_user) && !player_slot_is_guest(user_index) &&
		!window_manager_channel_in_use(4) && !window_manager_channel_in_use(2) && !window_manager_channel_in_use(0) &&
		!window_manager_channel_in_use(1) && !window_manager_channel_in_use(3) && window_manager_channel_in_use(5) &&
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
	for (long index = 0; index < 5; index++)
	{
		g_window_manager.windows_5[index].reset();
		window = &g_window_manager.windows_3[index];
		window->reset();
		window = &g_window_manager.windows_1[index];
		window->reset();
		if (index == 4)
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
	for (long index = 0; index < 5; index++)
	{
		g_window_manager.windows_3[index].reset();
		if (index == 4)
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

/* Tells whether the game is at the main menu: the focused screen of channel 5 is the main menu (6) or the
   press start screen (9). */
// @retail 0x14a224
bool window_manager_main_menu_focused(void)
{
	bool result = false;

	if (game_loop_running() && g_current_game_options->state == 3)
	{
		long screen = window_manager_focused_screen_id();

		if (screen == 6 || screen == 9)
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
	if (!window_manager_main_menu_focused() && g_window_manager_time_ms - g_window_manager.last_menu_focus_time >= 200)
	{
		return true;
	}
	return false;
}

void online_teams_enumerate_get_results(long task_index, DWORD *count, XUID *teams);
void online_team_get_details(long task_index, XUID const *team, XONLINE_TEAM *details);
long online_team_members_enumerate(long controller_index, XUID const *team);
void online_team_members_enumerate_get_results(long task_index, DWORD *count, XUID *members);
void online_team_member_get_details(long task_index, XUID const *member_user_id, XONLINE_TEAM_MEMBER *member);

/* Once the selected player's clans are listed, reads the details of the first one and starts listing its
   members. */
// @retail 0x1495aa
void window_manager_update_team_task(void)
{
	if (g_window_manager.team_task != NONE)
	{
		long status = online_task_poll(g_window_manager.team_task);
		bool finished = status != 0;

		if (status > 0 && status <= 2)
		{
			XUID teams[8];
			DWORD count = 8;

			online_teams_enumerate_get_results(g_window_manager.team_task, &count, teams);
			if ((long)count > 0)
			{
				long controller_index = player_slot_find_signed_in(1);

				if (controller_index >= 0 && controller_index < 4)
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

/* Once the clan's members are listed, reads the details of the selected player's membership. The settings
   hold the player's type (1 a user, 2 a friend) and then the player's ID. */
// @retail 0x14963e
void window_manager_update_team_members_task(void)
{
	if (g_window_manager.team_members_task != NONE)
	{
		long status = online_task_poll(g_window_manager.team_members_task);
		bool finished = status != 0 && status != 1;

		switch (status)
		{
		case 2:
		{
			XUID const *xuid = NULL;
			XUID members[100];
			DWORD count;

			switch (g_window_manager.settings.data[0])
			{
			case 1:
				xuid = (XUID const *)&g_window_manager.settings.data[1];
				break;
			case 2:
				xuid = (XUID const *)&g_window_manager.settings.data[1];
				break;
			}
			count = 100;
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
bool main_menu_music_silence_done(s_main_menu_music *music);

// @retail 0x14a217
bool window_manager_main_menu_music_silence_done(void)
{
	return main_menu_music_silence_done((s_main_menu_music *)&g_window_manager.main_menu_music);
}

bool online_get_logon_status(long *status);
void dialog_show_online_logon_error(long error, bool keep);

/* Reports a failed logon. While the logon is in progress (0) or connected (1), updates the clan lookups. */
// @retail 0x149570
void window_manager_update_online(void)
{
	long status;
	if (online_get_logon_status(&status))
	{
		bool connected = status == 0 || status == 1;
		dialog_show_online_logon_error(status, false);
		if (connected)
		{
			window_manager_update_team_task();
			window_manager_update_team_members_task();
		}
	}
}

bool window_manager_has_any_screen(void);
bool cutscene_is_playing(void);
bool simulation_is_waiting_to_run(void);
long controller_get_window_index(long controller);
void ui_play_sound(long sound);
c_ui_screen *__stdcall campaign_pause_screen_create(s_screen_parameters *parameters);
c_ui_screen *__stdcall mp_pause_game_open(s_screen_parameters *parameters);

/* The player index at the start of the slot is NONE until the user has a player. */
struct s_player_slot_player_view
{
	dword flags;
	long player_index;
};
typedef char assert_player_slot_player_view_size[(sizeof(s_player_slot_player_view) == 0x8) ? 1 : -1];

/* For a user with a player, button 12 plays a sound if any screen is current or pending. Otherwise it
   opens the shared pause screen unless a cutscene is playing. If the online menu can open, button 3
   clears all channel 5 windows and opens it. */
// @retail 0x149366
void window_manager_handle_campaign_event(s_event const *event)
{
	if (event->type == 5)
	{
		switch (event->param)
		{
		case 12:
		{
			long user = event->controller_index;
			if (((s_player_slot_player_view *)&g_player_slots[user])->player_index != NONE)
			{
				if (window_manager_has_any_screen())
				{
					ui_play_sound(2);
				}
				else if (!cutscene_is_playing())
				{
					window_manager_open_channel_5_screen(1 << user, (long)campaign_pause_screen_create);
				}
			}
			break;
		}
		case 3:
			if (window_manager_online_menu_can_open(event->controller_index))
			{
				for (long i = 0; i < 5; i++)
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

/* Button 12 uses the campaign's player and window checks, then checks whether the simulation is waiting
   to run in place of the cutscene check. It opens the pause screen in the user's own window (0 to 3).
   Button 3 works as in the campaign. */
// @retail 0x1493ef
void window_manager_handle_multiplayer_event(s_event const *event)
{
	if (event->type == 5)
	{
		switch (event->param)
		{
		case 12:
		{
			long user = event->controller_index;
			if (((s_player_slot_player_view *)&g_player_slots[user])->player_index != NONE)
			{
				if (window_manager_has_any_screen())
				{
					ui_play_sound(2);
				}
				else if (!simulation_is_waiting_to_run())
				{
					long player = controller_get_window_index(user);
					if (player >= 0 && player <= 3)
					{
						s_screen_parameters parameters;
						parameters.field_c = 0;
						screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << user, 5, player, (long)mp_pause_game_open);
						parameters.load(&parameters);
					}
				}
			}
			break;
		}
		case 3:
			if (window_manager_online_menu_can_open(event->controller_index))
			{
				for (long i = 0; i < 5; i++)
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
void window_manager_handle_event(s_event const *event)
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
