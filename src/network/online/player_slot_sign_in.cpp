// @flags /O1 /Oi /Gr
/* Signs a local slot in with a profile and an optional online user and signs it out again.
   Each controller has one slot (player_slots.h). The console has a single logon to Xbox Live,
   which all online users share.
   The waiting screen handles the initial logon and changes to its users. Signing everyone out
   ends the logon directly. Start at s_player_slot_profile::sign_in and s_player_slot_profile::sign_out. */

#include "base_definitions.h"
#include <string.h>
#include "player_slot_sign_in.h"
#include "player_slots.h"
#include "online_tasks.h"
#include "online_task_screen.h"
#include "dialog_screens.h"

#include "player_profile_storage.h"
#include "saved_preferences.h"
#include "player_slot_state.h"
#include "window_manager_events.h"
#include "network_voice.h"
#include "window_manager.h"
#include "online_mutelist.h"
#include "online_logon.h"
#include "dialog_callbacks.h"
#include "settings_and_options_screens.h"
#include "friends_and_clan_lists.h"
#include "window_manager_variables.h"

void __stdcall player_slot_set_profile(long controller_index, s_player_profile_settings *settings, long profile_index);
long online_logon_add_user(long controller_index, XONLINE_USER *user);
void __stdcall player_slot_on_logon_update(c_ui_screen *screen);
void player_slot_set_online_user(XONLINE_USER const *user, long index);
void online_get_logon_users(XONLINE_USER *users);
bool __stdcall dialog_callback_sign_out_player(long controller_index);

/* online_logon_update_qos_probe starts this connection probe. Its handle is NONE when idle. */
long g_online_logon_qos_probe = NONE;

/* Tells whether two gamertags are the same, including upper and lower case. */
// @retail 0x24b5bc
bool gamertag_is_equal(char const *first_gamertag, char const *second_gamertag)
{
	bool result = strcmp(first_gamertag, second_gamertag) == 0;

	return result;
}

// Starts out with no controller, profile, online user or pending task.
// @retail 0x24b5ed
s_player_slot_profile::s_player_slot_profile()
{
	controller_index = NONE;
	profile_index = NONE;
	memset(&settings, 0, sizeof(settings));
	memset(&user, 0, sizeof(user));
	memset(&unused258, 0, sizeof(unused258));
	callback = 0;
	task_type = _player_slot_task_none;
}

// Clears the pending choice and assigns this record to a controller.
// @retail 0x24b621
void s_player_slot_profile::initialize(long controller_index)
{
	profile_index = NONE;
	this->controller_index = controller_index;
	memset(&settings, 0, sizeof(settings));
	memset(&user, 0, sizeof(user));
	memset(&unused258, 0, sizeof(unused258));
	callback = 0;
	task_type = _player_slot_task_none;
}

// Loads a saved profile's settings for a later sign-in. NONE loads Guest, but sign_in requires a file index.
// A failed load leaves the profile index unchanged.
// @retail 0x24b652
void s_player_slot_profile::load_profile(long profile_index)
{
	if (player_profile_load(profile_index, &settings))
	{
		this->profile_index = profile_index;
	}
}

// Tests whether the online account has a nonzero user ID.
inline bool xuid_valid(XUID const *xuid)
{
	return xuid && xuid->qwUserID != 0;
}

/* Loads a saved profile and puts it into the slot at once, without logging on. That signs in a slot that was
   signed out. For an indexed, non-default profile, the slot records the online user's gamertag or clears it if
   there is no user ID. */
// @retail 0x24b70d
void s_player_slot_profile::apply_profile(long profile_index)
{
	char gamertag[XONLINE_GAMERTAG_SIZE];

	if (player_profile_load(profile_index, &settings))
	{
		gamertag[0] = 0;
		this->profile_index = profile_index;
		if (xuid_valid(&user.xuid))
		{
			strncpy(gamertag, user.szGamertag, (long)sizeof(gamertag));
			gamertag[(long)sizeof(gamertag) - 1] = 0;
		}
		player_slot_set_profile(controller_index, &settings, this->profile_index);
		global_preferences_set_profile_name(controller_index, (wchar_t const *)settings.name);
		player_slot_remember_gamertag(controller_index, gamertag);
	}
}

/* Signs the slot in with the pending profile. Local sign-in calls the callback immediately with true.
   Online sign-in saves the callback and passes false on completion, even on success.
   A file index of NONE passes false immediately, even for Guest. */
// @retail 0x24b664
void s_player_slot_profile::sign_in(player_sign_in_callback callback)
{
	if (profile_index != NONE)
	{
		if (xuid_valid(&user.xuid))
		{
			task_type = _player_slot_task_sign_in;
			this->callback = callback;
			sign_in_live();
		}
		else
		{
			char gamertag[XONLINE_GAMERTAG_SIZE] = { 0 };

			task_type = _player_slot_task_none;
			player_slot_set_profile(controller_index, &settings, profile_index);
			global_preferences_set_profile_name(controller_index, (wchar_t const *)settings.name);
			player_slot_remember_gamertag(controller_index, gamertag);
			if (callback)
			{
				callback(controller_index, true);
			}
		}
	}
	else if (callback)
	{
		callback(controller_index, false);
	}
}

/* Asks the player to confirm the sign-out and saves the callback for it. */
// @retail 0x24b6ea
void s_player_slot_profile::confirm_sign_out(player_sign_in_callback callback, long dialog_id)
{
	this->callback = callback;
	dialog_confirm_show(_window_channel_submenu, k_window_channel_shared_window, 1 << controller_index,
		dialog_callback_sign_out_player, dialog_id);
}

/* Tries to start or join a logon. If the dialog channel is busy, nothing starts and nothing tries again
   later, but the task type and the callback stay set.
   Otherwise stops voice before requesting the task. If the task starts, opens a waiting screen.
   If no task starts, tries to restart voice and passes false to the callback if one is set. */
// @retail 0x24b824
void s_player_slot_profile::sign_in_live()
{
	if (!window_manager_channel_in_use(_window_channel_dialog))
	{
		long task;

		voice_stop_engine();
		task = online_logon_add_user(controller_index, &user);
		if (task != NONE)
		{
			g_online_logon_qos_probe = NONE;
			online_task_screen_open(controller_index, task, (long)player_slot_on_logon_update, 0, (long)this);
		}
		else
		{
			sign_in_failed();
		}
	}
}

/* Ends a failed or canceled sign-in without closing the shared logon.
   Tries to restart voice and passes false to the callback if one is set. */
// @retail 0x24ba33
void s_player_slot_profile::sign_in_failed()
{
	voice_start_engine();
	task_type = _player_slot_task_none;
	if (callback)
	{
		callback(controller_index, false);
	}
}

/* Signs out locally or requests online removal. A busy dialog channel blocks online sign-out.
   While logged on, online sign-out signs everyone out if at most one slot is signed in, counting offline players.
   If removal returns no task, the profile stays cleared, voice stays stopped and the callback is skipped. */
// @retail 0x24b779
void s_player_slot_profile::sign_out()
{
	if (TEST_FIELD_BIT(g_player_slots[controller_index].live))
	{
		if (window_manager_channel_in_use(_window_channel_dialog))
		{
			return;
		}
		task_type = _player_slot_task_sign_out;
		if (online_is_logged_on() && player_slot_count_active() <= 1)
		{
			player_slots_sign_out_all();
		}
		else
		{
			long task;

			player_slot_clear_profile(controller_index);
			player_slot_set_online(controller_index, false);
			voice_stop_engine();
			online_mutelist_dispose(controller_index);
			task = online_logon_remove_user(controller_index);
			if (task != NONE)
			{
				g_online_logon_qos_probe = NONE;
				online_task_screen_open(controller_index, task, (long)player_slot_on_logon_update, 0, (long)this);
			}
			return;
		}
	}
	else
	{
		player_slot_sign_out(controller_index);
		task_type = _player_slot_task_none;
	}
	if (callback)
	{
		callback(controller_index, true);
	}
}

/* Finishes an online sign-out. Signs out the slot and its guests, tries to restart voice and passes false
   to the callback if one is set. A sign-out normally ends here, because a removed user is absent from the
   logon results. This also runs if the removal task fails or the waiting screen closes early while
   logged on with a change-users task for this controller. */
// @retail 0x24ba50
void s_player_slot_profile::signed_out()
{
	player_slot_sign_out_guests(controller_index);
	player_slot_sign_out(controller_index);
	voice_start_engine();
	task_type = _player_slot_task_none;
	if (callback)
	{
		callback(controller_index, false);
	}
}

/* Requests sign-out and returns true to close the confirmation,
   even if a busy dialog channel blocks online sign-out. */
// @retail 0x24ba7d
bool __stdcall dialog_callback_sign_out_player(long controller_index)
{
	player_slot_profile_get(controller_index)->sign_out();
	return true;
}

// Fails a pending sign-in or completes a pending sign-out when the waiting screen closes
// during a change to the users of an existing logon.
// @retail 0x24bac5
void player_slot_on_task_close(void *profile_argument)
{
	s_player_slot_profile *profile = (s_player_slot_profile *)profile_argument;

	if (profile->task_type == _player_slot_task_sign_in)
	{
		profile->sign_in_failed();
	}
	else if (profile->task_type == _player_slot_task_sign_out)
	{
		profile->signed_out();
	}
}

/* Completes the pending task after the logon succeeds. Sign-in applies the profile and online user and
   reports any waiting message. Sign-out clears the slot and its guests. Both pass false to the callback,
   which receives true only for a change that finished at once. */
// @retail 0x24b971
void s_player_slot_profile::task_succeeded()
{
	XONLINE_USER users[XONLINE_MAX_LOGON_USERS];

	// As in the original, the logon users are copied here and the copy goes unused.
	online_get_logon_users(users);
	if (task_type == _player_slot_task_sign_in)
	{
		task_type = _player_slot_task_none;
		player_slot_set_online(controller_index, true);
		player_slot_set_profile(controller_index, &settings, profile_index);
		global_preferences_set_profile_name(controller_index, (wchar_t const *)settings.name);
		player_slot_set_online_user(&user, controller_index);
		player_slot_remember_gamertag(controller_index, user.szGamertag);
		player_slot_refresh_clan(controller_index);
		if (g_online_logon_message_waiting)
		{
			dialog_choice_show(_window_channel_dialog, _dialog_account_message_waiting, k_window_channel_shared_window,
				1 << controller_index, dialog_callback_dashboard_online_menu, 0, 0);
			g_online_logon_message_waiting = false;
		}
	}
	else if (task_type == _player_slot_task_sign_out)
	{
		task_type = _player_slot_task_none;
		player_slot_sign_out_guests(controller_index);
		player_slot_sign_out(controller_index);
	}
	if (callback)
	{
		callback(controller_index, false);
	}
}

enum
{
	k_logon_text_block = 0,
	_sign_in_title = 0,
	_sign_in_description = 1,
	_sign_out_title = 2,
	_sign_out_description = 3
};

// Sets the waiting screen's title and description for sign-in or sign-out.
// @retail 0x24ba99
void s_player_slot_profile::show_task_text(c_online_task_screen *screen)
{
	if (task_type == _player_slot_task_sign_in)
	{
		screen->set_title_from_block(k_logon_text_block, _sign_in_title);
		screen->set_description_from_block(k_logon_text_block, _sign_in_description);
	}
	else
	{
		screen->set_title_from_block(k_logon_text_block, _sign_out_title);
		screen->set_description_from_block(k_logon_text_block, _sign_out_description);
	}
}

/* Records the window manager time in milliseconds when the screen last handled a logon result. */
dword g_player_slot_logon_finish_time;

// Updates the waiting screen until the logon and any connection probe finish, then handles the result.
// Sign-in requires a connection and a user ID, gamertag and no error for this controller.
// A failed check still completes sign-out. A missing task closes the screen without resolving the request.
// @retail 0x24b869
void __stdcall player_slot_on_logon_update(c_ui_screen *screen_base)
{
	c_online_task_screen *screen = (c_online_task_screen *)screen_base;
	// The waiting screen stores the profile pointer in its callback argument.
	s_player_slot_profile *profile = *(s_player_slot_profile **)screen->callback_argument;
	long task = screen->task_index;
	profile->show_task_text(screen);
	if (task != NONE && online_task_from_index(task))
	{
		bool probe_complete = false;
		if (!online_logon_update_qos_probe(task, &probe_complete) || probe_complete)
		{
			// online_task_screen_finish closes the screen's task. That is right for a change of users.
			// All online users share the logon task, so the screen must let go of it first.
			// Reusing the probe byte here matches the original store.
			bool &keep_logon_running = probe_complete;
			keep_logon_running = online_task_get_type(task) == _online_task_type_logon;
			long status = online_task_get_logon_status(task);
			XONLINE_USER users[XONLINE_MAX_LOGON_USERS];
			online_get_logon_users(users);
			if (status == _online_logon_connected && users[profile->controller_index].xuid.qwUserID &&
				users[profile->controller_index].szGamertag[0] && users[profile->controller_index].hr >= 0)
			{
				if (keep_logon_running)
				{
					screen->task_index = NONE;
				}
				online_task_screen_finish(screen);
				profile->task_succeeded();
			}
			else
			{
				if (profile->task_type == _player_slot_task_sign_in)
				{
					profile->sign_in_failed();
				}
				else
				{
					profile->signed_out();
				}
				if (keep_logon_running)
				{
					screen->task_index = NONE;
				}
				online_task_screen_finish(screen);
			}
			g_player_slot_logon_finish_time = g_window_manager_time_ms;
		}
	}
	else
	{
		online_task_screen_finish(screen);
	}
}
