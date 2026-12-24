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

/* the connection probe of the logon under way (online_logon_update_qos_probe starts it), or NONE */
long g_online_logon_qos_probe = NONE;

/* tells whether two gamertags are equal, upper and lower case included */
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

/* loads the settings of a profile without signing in; the index stays as it was when the load fails */
// @retail 0x24b652
void s_player_slot_profile::set_profile_index(long profile_index)
{
	if (player_profile_load(profile_index, &settings))
	{
		this->profile_index = profile_index;
	}
}

/* tells whether a user id is set */
inline bool xuid_valid(XUID const *xuid)
{
	return xuid && xuid->qwUserID != 0;
}

/* signs the slot in with a profile at once, without a logon, and stores the gamertag of the slot's online
   user in that profile (an empty one without such a user) */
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

/* signs the slot in with the profile that was set. With an online user this starts the logon, and the
   callback comes when that ends; else the callback gets true at once, or false when no profile is set */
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

/* asks the player with the given dialog to confirm the sign out; the callback comes when that ends */
// @retail 0x24b6ea
void s_player_slot_profile::show_dialog(player_sign_in_callback callback, long dialog_id)
{
	this->callback = callback;
	dialog_choice_show_default(3, 4, 1 << player, dialog_callback_sign_out_player, dialog_id);
}

/* starts the logon of the online user, with a screen that waits for it; does nothing while a screen is in
   window channel 1. Voice stops for the time of the logon */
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

/* the logon failed or was given up: voice starts again and the callback gets false */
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

/* signs the slot out. An online user is logged off first, with a screen that waits for it; when no other
   slot is signed in, the whole logon ends at once instead. Does nothing for an online user while a screen
   is in window channel 1 */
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

/* the logoff failed or was cut short: signs the slot out all the same, with the guests of its account */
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

/* the player confirmed the dialog of show_dialog */
// @retail 0x24ba7d
bool __stdcall dialog_callback_sign_out_player(long controller_index)
{
	player_slot_profile_get(controller_index)->sign_out();
	return true;
}

/* the waiting screen closed before its task ended: a sign in counts as failed, a sign out as done. data is
   the slot's s_player_slot_profile, which friends_and_clan_lists.cpp passes untyped */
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

/* the online task succeeded: a sign in now puts the profile and the online user on the slot, and tells of
   waiting messages; a sign out clears the slot and the guests of its account. The callback gets false in
   both cases, although the task succeeded */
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

/* sets the waiting screen's title and description, for a sign in or for a sign out */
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
#if !GAME_BUILD // a field of the window manager in the whole game (globals.h)
extern dword g_window_manager_time_ms;
#endif
/* when the last sign in or sign out ended, in milliseconds */
dword g_player_slot_logon_finish_time;

// Updates the waiting screen of a sign-in or sign-out. Once the logon and its connection probe are done, the
// logon status (1 is connected) decides how the slot's task ends, and the screen closes.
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
