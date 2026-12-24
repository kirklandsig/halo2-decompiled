// @flags /O1 /Oi /Gr
/* Signs a local player slot in with a profile, and with an online user when it has one, and signs it out
   again. The logon to the online service and the logoff run as an online task, behind a screen that waits
   for it (online_task_screen.h). */

#include "base_definitions.h"
#include <string.h>
#include "player_slot_sign_in.h"
#include "online_task_screen.h"
#include "dialog_screens.h"

bool player_profile_load(long profile_index, s_player_profile_settings *settings);
void __stdcall player_slot_set_profile(long player, s_player_profile_settings *settings, long profile_index);
void global_preferences_set_profile_name(long index, wchar_t const *name);
void player_slot_remember_gamertag(long index, char const *name);
bool window_manager_channel_in_use(long channel);
void voice_start_engine(void);
void voice_stop_engine(void);
long online_logon_add_user(long player, XONLINE_USER *user);
void online_task_screen_open(long controller_index, long task_index, long callback, long value, long context);
void __stdcall player_slot_on_logon_update(c_ui_screen *screen);
bool online_is_logged_on();
short player_slot_count_active(void);
void player_slots_sign_out_all(void);
void player_slot_clear_profile(long index);
void player_slot_set_online(long index, bool active);
void player_slot_sign_out(long index);
void online_mutelist_dispose(long controller_index);
long __stdcall online_logon_remove_user(long controller_index);
void player_slot_sign_out_guests(long controller);
void player_slot_refresh_clan(long index);
void player_slot_set_online_user(XONLINE_USER const *user, long index);
void online_get_logon_users(XONLINE_USER *users);
bool __stdcall dialog_callback_dashboard_online_menu(long controller_index);
extern bool g_online_logon_message_waiting;
bool __stdcall dialog_callback_sign_out_player(long controller_index);

/* online_logon_update_qos_probe starts this connection probe. Its handle is NONE when idle. */
long g_online_logon_qos_probe = NONE;

/* Gamertag comparisons are case-sensitive. */
// @retail 0x24b5bc
bool gamertag_is_equal(char const *a, char const *b)
{
	bool result = strcmp(a, b) == 0;

	return result;
}

// @retail 0x24b5ed
s_player_slot_profile::s_player_slot_profile()
{
	player = NONE;
	profile_index = NONE;
	memset(&settings, 0, sizeof(settings));
	memset(&user, 0, sizeof(user));
	memset(&value258, 0, sizeof(value258));
	callback = 0;
	task_type = 0;
}

// @retail 0x24b621
void s_player_slot_profile::initialize(long player)
{
	profile_index = NONE;
	this->player = player;
	memset(&settings, 0, sizeof(settings));
	memset(&user, 0, sizeof(user));
	memset(&value258, 0, sizeof(value258));
	callback = 0;
	task_type = 0;
}

/* Loads settings without signing in. A failed load leaves the profile index unchanged. */
// @retail 0x24b652
void s_player_slot_profile::set_profile_index(long profile_index)
{
	if (player_profile_load(profile_index, &settings))
	{
		this->profile_index = profile_index;
	}
}

inline bool xuid_valid(XUID const *xuid)
{
	return xuid && xuid->qwUserID != 0;
}

/* Applies the profile without logging on. For an indexed, non-default profile, the slot records
   the online user's gamertag or clears it if there is no user ID. */
// @retail 0x24b70d
void s_player_slot_profile::set_profile(long profile_index)
{
	char name[16];

	if (player_profile_load(profile_index, &settings))
	{
		name[0] = 0;
		this->profile_index = profile_index;
		if (xuid_valid(&user.xuid))
		{
			strncpy(name, user.szGamertag, 16);
			name[15] = 0;
		}
		player_slot_set_profile(player, &settings, this->profile_index);
		global_preferences_set_profile_name(player, (wchar_t const *)settings.name);
		player_slot_remember_gamertag(player, name);
	}
}

/* Local sign-in calls back immediately with true. A missing profile gives false.
   With an online user the slot saves the callback and tries to start a logon. */
// @retail 0x24b664
void s_player_slot_profile::sign_in(player_sign_in_callback callback)
{
	if (profile_index != NONE)
	{
		if (xuid_valid(&user.xuid))
		{
			task_type = 1;
			this->callback = callback;
			sign_in_live();
		}
		else
		{
			char name[16] = { 0 };

			task_type = 0;
			player_slot_set_profile(player, &settings, profile_index);
			global_preferences_set_profile_name(player, (wchar_t const *)settings.name);
			player_slot_remember_gamertag(player, name);
			if (callback)
			{
				callback(player, true);
			}
		}
	}
	else if (callback)
	{
		callback(player, false);
	}
}

/* Saves the callback for sign-out and asks the player to confirm. */
// @retail 0x24b6ea
void s_player_slot_profile::show_dialog(player_sign_in_callback callback, long dialog_id)
{
	this->callback = callback;
	dialog_choice_show_default(3, 4, 1 << player, dialog_callback_sign_out_player, dialog_id);
}

/* Leaves the request pending if channel 1 is busy. Otherwise stops voice and opens a waiting
   screen for the logon, or reports failure if the task cannot start. */
// @retail 0x24b824
void s_player_slot_profile::sign_in_live()
{
	if (!window_manager_channel_in_use(1))
	{
		long task;

		voice_stop_engine();
		task = online_logon_add_user(player, &user);
		if (task != NONE)
		{
			g_online_logon_qos_probe = NONE;
			online_task_screen_open(player, task, (long)player_slot_on_logon_update, 0, (long)this);
		}
		else
		{
			sign_in_failed();
		}
	}
}

/* A failed or cancelled logon restarts voice and passes false to the callback. */
// @retail 0x24ba33
void s_player_slot_profile::sign_in_failed()
{
	voice_start_engine();
	task_type = 0;
	if (callback)
	{
		callback(player, false);
	}
}

/* Online sign-out returns immediately if channel 1 is busy. If logged on with at most one signed-in
   slot, the game signs everyone out. Otherwise it clears the profile before removing the online user
   and returns without calling back if removal yields no task. */
// @retail 0x24b779
void s_player_slot_profile::sign_out()
{
	if (TEST_FIELD_BIT(((s_player_slot_sign_in_view *)g_player_slots)[player].live))
	{
		if (window_manager_channel_in_use(1))
		{
			return;
		}
		task_type = 2;
		if (online_is_logged_on() && player_slot_count_active() <= 1)
		{
			player_slots_sign_out_all();
		}
		else
		{
			long task;

			player_slot_clear_profile(player);
			player_slot_set_online(player, false);
			voice_stop_engine();
			online_mutelist_dispose(player);
			task = online_logon_remove_user(player);
			if (task != NONE)
			{
				g_online_logon_qos_probe = NONE;
				online_task_screen_open(player, task, (long)player_slot_on_logon_update, 0, (long)this);
			}
			return;
		}
	}
	else
	{
		player_slot_sign_out(player);
		task_type = 0;
	}
	if (callback)
	{
		callback(player, true);
	}
}

/* Even if the user is absent from the logon results or the screen closes early, the slot and
   its guests sign out. Voice restarts and the callback receives false. */
// @retail 0x24ba50
void s_player_slot_profile::signed_out()
{
	player_slot_sign_out_guests(player);
	player_slot_sign_out(player);
	voice_start_engine();
	task_type = 0;
	if (callback)
	{
		callback(player, false);
	}
}

/* Confirming the dialog opened by show_dialog starts sign-out. */
// @retail 0x24ba7d
bool __stdcall dialog_callback_sign_out_player(long controller_index)
{
	player_slot_profile_get(controller_index)->sign_out();
	return true;
}

/* When the waiting screen closes with a task still pending, fail a sign-in or finish a sign-out.
   The screen passes the slot's s_player_slot_profile through data. */
// @retail 0x24bac5
void player_slot_on_task_close(void *data)
{
	s_player_slot_profile *profile = (s_player_slot_profile *)data;

	if (profile->task_type == 1)
	{
		profile->sign_in_failed();
	}
	else if (profile->task_type == 2)
	{
		profile->signed_out();
	}
}

/* Sign-in applies the profile and online user and reports any waiting message. Sign-out clears
   the slot and its guests. Both paths pass false to the callback even on success. */
// @retail 0x24b971
void s_player_slot_profile::task_succeeded()
{
	XONLINE_USER users[4];

	online_get_logon_users(users);
	if (task_type == 1)
	{
		task_type = 0;
		player_slot_set_online(player, true);
		player_slot_set_profile(player, &settings, profile_index);
		global_preferences_set_profile_name(player, (wchar_t const *)settings.name);
		player_slot_set_online_user(&user, player);
		player_slot_remember_gamertag(player, user.szGamertag);
		player_slot_refresh_clan(player);
		if (g_online_logon_message_waiting)
		{
			dialog_choice_show(1, 0x28, 4, 1 << player, dialog_callback_dashboard_online_menu, 0, 0);
			g_online_logon_message_waiting = false;
		}
	}
	else if (task_type == 2)
	{
		task_type = 0;
		player_slot_sign_out_guests(player);
		player_slot_sign_out(player);
	}
	if (callback)
	{
		callback(player, false);
	}
}

/* The first pair of strings describes sign-in and the second describes sign-out. */
// @retail 0x24ba99
void s_player_slot_profile::show_task_text(c_online_task_screen *screen)
{
    if (task_type == 1)
    {
        screen->set_title_from_block(0, 0);
        screen->set_description_from_block(0, 1);
    }
    else
    {
        screen->set_title_from_block(0, 2);
        screen->set_description_from_block(0, 3);
    }
}

#include "online_tasks.h"
bool online_logon_update_qos_probe(long task_index, bool *completion);
void online_task_screen_finish(c_online_task_screen *screen);
#if !GAME_BUILD // The PC build reads the time from the window manager in globals.h.
extern dword g_window_manager_time_ms;
#endif
/* Records the window manager time in milliseconds when the screen last handled a logon result. */
dword g_player_slot_logon_finish_time;

// Waits for the logon and any connection probe. Even for sign-out, success requires status 1
// (connected) and a user ID, a gamertag and no error for this slot. A missing task just closes the screen.
// @retail 0x24b869
void __stdcall player_slot_on_logon_update(c_ui_screen *screen_base)
{
    c_online_task_screen *screen = (c_online_task_screen *)screen_base;
    s_player_slot_profile *profile = *(s_player_slot_profile **)screen->callback_argument;
    long task = screen->task_index;
    profile->show_task_text(screen);
    if (task != NONE && online_task_from_index(task))
    {
        bool complete = false;
        if (!online_logon_update_qos_probe(task, &complete) || complete)
        {
            complete = online_task_get_type(task) == 0;
            long status = online_task_get_logon_status(task);
            XONLINE_USER users[4];
            online_get_logon_users(users);
            if (status == 1 && users[profile->player].xuid.qwUserID &&
                users[profile->player].szGamertag[0] && users[profile->player].hr >= 0)
            {
                if (complete) screen->task_index = NONE;
                online_task_screen_finish(screen);
                profile->task_succeeded();
            }
            else
            {
                if (profile->task_type == 1) profile->sign_in_failed();
                else profile->signed_out();
                if (complete) screen->task_index = NONE;
                online_task_screen_finish(screen);
            }
            g_player_slot_logon_finish_time = g_window_manager_time_ms;
        }
    }
    else online_task_screen_finish(screen);
}
