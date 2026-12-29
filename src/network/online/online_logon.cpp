// @flags /O2 /arch:SSE /Gr
/* Signs players in to Xbox Live and out again. Lists stored accounts and the services the logon asks for,
   and handles mute lists, passcodes and the presence that friends see. Also looks up game titles, reads
   accepted game invitations and reports completed online file transfers.
   Start at online_logon_add_user for sign-in and online_logon_remove_user for sign-out. */

#include "transport_and_bandwidth.h"

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include "online_tasks.h"
#include "online_presence.h"
#include "online_player_status_texts.h"
#include "globals.h"
#include "session_channel_observer.h"
#include "network_configuration_records.h"
#include "pending_messages.h"
#include "online_logon.h"
#include "gamepad_buttons.h"
#include "online_mutelist.h"
#include "pending_message_queue.h"
#include "player_slot_state.h"
#include "player_slots.h"
#include "network_bandwidth_estimate.h"
#include "online_storage.h"
#include "matchmaking_hopper.h"

/* The Xbox Live services that the game asks for at sign-in, by the service's own numbers. The first eleven appear
   only here, so nothing in the game tells what each of them does. Result upload is the only optional service.
   online_logon_finish records which services it found. */
s_online_service g_online_logon_service_table[k_online_service_count] =
{
	{ 0x2, 1, false },
	{ 0x4, 1, false },
	{ 0x6, 1, false },
	{ 0x7, 1, false },
	{ 0x8, 1, false },
	{ 0x9, 1, false },
	{ 0xd, 1, false },
	{ 0xf, 1, false },
	{ 0x10, 1, false },
	{ 0x12, 1, false },
	{ 0x13, 1, false },
	{ k_online_service_20, 1, false },
	{ k_online_service_result_upload, 0, false },
};

// Gets the name of a game in the console's language, or "?" if it is not known.
// @retail 0x6b590
void online_get_title_name(DWORD title_id, WCHAR *name, long name_length)
{
	DWORD language = XGetLanguage();
	if (FAILED(XOnlineFriendsGetTitleName(title_id, language, name_length, name)))
	{
		wcsncpy(name, L"?", name_length - 1);
		name[name_length - 1] = 0;
	}
}

// Copies the users of the current logon; all four are empty if there is none.
// @retail 0x6ced0
void online_get_logon_users(XONLINE_USER *users)
{
	memset(users, 0, sizeof(XONLINE_USER) * XONLINE_MAX_LOGON_USERS);
	XONLINE_USER *logon_users = XOnlineGetLogonUsers();
	if (logon_users)
		memcpy(users, logon_users, sizeof(XONLINE_USER) * XONLINE_MAX_LOGON_USERS);
}

#include "online_presence_clear.h"

/* Starts the mute list of each signed in user anew. Guests have none. */
// @retail 0x6c170
void online_mutelists_refresh(XONLINE_USER *users)
{
	for (long i = 0; i != NONE; i = controller_index_next(i))
	{
		XONLINE_USER *user = &users[i];
		if (user->xuid.qwUserID != 0 && user->szGamertag[0] && SUCCEEDED(user->hr))
		{
			XUID *xuid = online_user_get_xuid(users + i);
			if (!XOnlineIsUserGuest(xuid->dwUserFlags))
			{
				online_mutelist_dispose(i);
				online_mutelist_startup(i);
				online_mutelist_get(i);
			}
		}
	}
}

// Tells whether any user of the current logon needs account management or has a message waiting, as an
// e_online_logon_users_status. Account management takes precedence. Other user errors leave the status unchanged.
// @retail 0x6c6c0
long online_get_logon_users_status(void)
{
	XONLINE_USER users[XONLINE_MAX_LOGON_USERS];
	long status = _online_logon_users_fine;

	online_get_logon_users(users);
	for (long i = 0; i < XONLINE_MAX_LOGON_USERS; i++)
	{
		XONLINE_USER *const &user = &users[i];
		HRESULT hr = user->hr;
		if (user && user->xuid.qwUserID != 0 && hr != S_OK)
		{
			if (hr == XONLINE_S_LOGON_USER_HAS_MESSAGE)
				status = _online_logon_users_have_message;
			else if (hr == XONLINE_E_LOGON_USER_ACCOUNT_REQUIRES_MANAGEMENT)
				return _online_logon_users_need_management;
		}
	}
	return status;
}

// Gives the same status as online_get_logon_users_status, but from the results of a task that changed the users
// of the logon.
// @retail 0x6c750
long online_task_get_change_logon_status(s_online_operation_record *task)
{
	HRESULT results[XONLINE_MAX_LOGON_USERS];
	long status = _online_logon_users_fine;

	XOnlineChangeLogonUsersTaskGetResults((XONLINETASK_HANDLE)task->handle, results);
	for (long i = 0; i < XONLINE_MAX_LOGON_USERS; i++)
	{
		HRESULT hr = results[i];
		if (hr != S_OK)
		{
			if (hr == XONLINE_S_LOGON_USER_HAS_MESSAGE)
				status = _online_logon_users_have_message;
			else if (hr == XONLINE_E_LOGON_USER_ACCOUNT_REQUIRES_MANAGEMENT)
				return _online_logon_users_need_management;
		}
	}
	return status;
}

// Lists the services for XOnlineLogon. service_ids has room for k_online_service_count numbers.
// @retail 0x6c7a0
void online_get_service_ids(DWORD *service_ids)
{
	for (long i = 0; i < k_online_service_count; i++)
		service_ids[i] = g_online_logon_service_table[i].service_id;
}

// Gets the accounts stored on the console and its memory units and returns their count.
// users must have room for k_maximum_stored_users accounts.
// The two clock reads around the call go unused. They stand to match the original's code.
// @retail 0x6c800
DWORD online_get_users(XONLINE_USER *users)
{
	DWORD user_count;

	GetTickCount();
	HRESULT hr = XOnlineGetUsers(users, &user_count);
	GetTickCount();
	if (FAILED(hr))
		user_count = 0;
	return user_count;
}

// Tells whether an account asks for its passcode at sign-in. A guest never does.
// @retail 0x6c830
bool online_user_requires_passcode(const XONLINE_USER *user)
{
	bool result = false;
	if (!XOnlineIsUserGuest(user->xuid.dwUserFlags) && (user->dwUserOptions & XONLINE_USER_OPTION_REQUIRE_PASSCODE))
		result = true;
	return result;
}

// Gets the passcode key of a controller button, or 0 for a button that no passcode can use. button is an
// e_gamepad_button.
// @retail 0x6c850
byte online_passcode_from_button(byte button)
{
	switch (button)
	{
	case _gamepad_button_x:
		return XONLINE_PASSCODE_GAMEPAD_X;
	case _gamepad_button_y:
		return XONLINE_PASSCODE_GAMEPAD_Y;
	case _gamepad_button_left_trigger:
		return XONLINE_PASSCODE_GAMEPAD_LEFT_TRIGGER;
	case _gamepad_button_right_trigger:
		return XONLINE_PASSCODE_GAMEPAD_RIGHT_TRIGGER;
	case _gamepad_button_pad_up:
		return XONLINE_PASSCODE_DPAD_UP;
	case _gamepad_button_pad_down:
		return XONLINE_PASSCODE_DPAD_DOWN;
	case _gamepad_button_pad_left:
		return XONLINE_PASSCODE_DPAD_LEFT;
	case _gamepad_button_pad_right:
		return XONLINE_PASSCODE_DPAD_RIGHT;
	default:
		return 0;
	}
}

/* Turns minutes into the code that friends read as a time (s_online_presence). Codes 0 to 59 count minutes. From
   one hour the steps are five minutes, then ten minutes from three hours. Code 126 covers ten hours or more. */
#define ENCODE_MINUTES(result, minutes) \
	if ((minutes) < k_presence_five_minute_start) \
		(result) = (byte)(minutes); \
	else if ((minutes) < k_presence_ten_minute_threshold) \
		(result) = (byte)(((minutes) - k_presence_five_minute_start) / k_presence_five_minute_step + \
			k_presence_five_minute_start); \
	else if ((minutes) < k_presence_maximum_minutes) \
		(result) = (byte)(((minutes) - k_presence_ten_minute_threshold) / k_presence_ten_minute_step + \
			k_presence_ten_minute_start); \
	else \
		(result) = k_presence_time_saturated

// Packs the player's activity, elapsed time, multiplayer mode and lobby privacy for friends to read.
// A positive state time takes precedence over session time. If neither is positive,
// online_friend_get_presence_status reports one minute in the state.
// @retail 0x6cf00
void online_presence_build(s_online_presence *presence, const s_online_presence_source *source)
{
	*(dword *)presence = 0;
	presence->signature = k_online_presence_signature;

	byte time = 0;
	if (source->state_minutes > 0)
	{
		ENCODE_MINUTES(time, source->state_minutes);
	}
	else if (source->session_minutes > 0)
	{
		ENCODE_MINUTES(time, source->session_minutes);
		time += k_presence_first_session_time;
	}
	presence->time = time;

	byte state = 0;
	switch (source->state)
	{
	case _friend_presence_in_menus:
		state = 0;
		break;
	case _friend_presence_unused_2:
		state = k_presence_unused_state_2_flag;
		break;
	case _friend_presence_unused_3:
		state = k_presence_unused_state_3_flag;
		break;
	case _friend_presence_unused_4:
		state = k_presence_unused_state_2_flag | k_presence_unused_state_3_flag;
		break;
	case _friend_presence_in_campaign:
		state = k_presence_in_game_flag;
		break;
	case _friend_presence_in_multiplayer:
		state = k_presence_in_game_flag | k_presence_multiplayer_flag;
		break;
	}
	presence->state = state;
	presence->multiplayer_mode = source->multiplayer_mode;
	presence->lobby_privacy = source->lobby_privacy;
}

// Gets the last game invitation that a user accepted in another game and returns true if the service reports success.
// The start screen checks the invitation's age before offering to join. A zero acceptance time fails that check
// on a console with a current clock. The port's offline service returns failure.
// @retail 0x6d210
bool online_get_accepted_game_invite(XONLINE_ACCEPTED_GAMEINVITE *invite)
{
	return SUCCEEDED(XOnlineFriendsGetAcceptedGameInvite(invite));
}

// Closes the connection to k_online_service_20 if the logon found it and the service address lookup succeeds.
// The game tries this each time before it asks to add a user to the logon or to remove one.
// @retail 0x6d220
void online_disconnect_from_service_20(void)
{
	bool found = false;

	for (long i = 0; i < k_online_service_count; i++)
	{
		if (g_online_logon_service_table[i].service_id == k_online_service_20)
			found = g_online_logon_service_table[i].is_available;
	}
	if (found)
	{
		XONLINE_SERVICE_INFO info;
		if (SUCCEEDED(XOnlineGetServiceInfo(k_online_service_20, &info)))
			XNetUnregisterInAddr(info.serviceIP);
	}
}

// Signs a user in on a controller: starts a logon, or adds the user to the users of the current one. Returns the
// task or NONE.
// @retail 0x6c8b0
long online_logon_add_user(long controller, XONLINE_USER *user)
{
	long result = NONE;
	if (g_transport_globals.initialized && g_transport_globals.started)
	{
		if (g_online_logon_task_index == NONE)
		{
			// The first controller signs in alone and requests the services.
			XONLINE_USER users[XONLINE_MAX_LOGON_USERS];
			memset(users, 0, sizeof(users));
			users[controller] = *user;
			g_online_logon_task_index = online_task_new();
			s_online_operation_record *task = online_task_from_index(g_online_logon_task_index);
			if (task)
			{
				DWORD services[k_online_service_count];
				online_get_service_ids(services);
				g_online_logon_message_waiting = false;
				if (SUCCEEDED(XOnlineLogon(users, services, k_online_service_count, 0,
					(XONLINETASK_HANDLE *)&task->handle)))
				{
					task->flags = _online_task_started_flag;
					task->type = _online_task_type_logon;
					task->controller_index = NONE;
					result = g_online_logon_task_index;
				}
				else
				{
					online_task_close(g_online_logon_task_index);
					g_online_logon_task_index = NONE;
				}
			}
		}
		else
		{
			// The other controllers keep their signed-in users.
			XONLINE_USER users[XONLINE_MAX_LOGON_USERS];
			memset(users, 0, sizeof(users));
			users[controller] = *user;
			for (long i = 0; i < XONLINE_MAX_LOGON_USERS; i++)
			{
				if (i != controller && (bool)g_player_slots[i].live)
					users[i] = ((const s_player_slot_view *)&g_player_slots[i])->user;
			}
			// A separate task tracks the change for this controller.
			long index = online_task_new_if_logged_on();
			s_online_operation_record *task = online_task_try_get(index);
			if (task)
			{
				g_online_logon_message_waiting = false;
				online_disconnect_from_service_20();
				if (SUCCEEDED(XOnlineChangeLogonUsers(users, 0, (XONLINETASK_HANDLE *)&task->handle)))
				{
					task->flags = _online_task_started_flag;
					task->type = _online_task_type_change_users;
					task->controller_index = controller;
					result = index;
				}
				else
					online_task_close(index);
			}
		}
	}
	return result;
}

extern s_pending_request g_online_daily_message_request;

// Ends the logon for all users. If there is a logon task, cancels pending transfers and closes all online tasks.
// Always clears the slots' online users, stops bandwidth control and runs the transport reset callbacks.
// Marks the daily message, playlists and network configuration unavailable until a download or fallback supplies them.
// @retail 0x6cb60
void online_logon_end(void)
{
	if (g_online_logon_task_index != NONE)
	{
		for (long i = 0; i < k_maximum_pending_messages; i++)
			pending_message_finish(i, _pending_message_result_canceled);
		online_tasks_dispose_all();
		g_online_logon_task_index = NONE;
	}
	for (long controller = 0; controller != NONE; controller = controller_index_next(controller))
		player_slot_clear_online_user(controller);
	g_transport_and_bandwidth_globals.observer->bandwidth_control_enabled = false;
	g_transport_and_bandwidth_globals.is_estimation_enabled = false;
	bandwidth_estimate_recalculate();
	for (long i = 0; i < g_transport_globals.transition_function_count; i++)
		if (g_transport_globals.reset_functions[i])
			g_transport_globals.reset_functions[i](g_transport_globals.contexts[i]);
	g_online_daily_message_request.flags &= (word)~_pending_request_has_data_flag;
	g_matchmaking_hopper_request.flags &= (word)~_pending_request_has_data_flag;
	g_network_configuration_online_file.flags &= (word)~_pending_request_has_data_flag;
}

// Turns the result code of an online file task into an e_online_storage_status, reports it to the request that waits
// for the task and closes the task. storage_error in online_storage.cpp sorts the service's error codes into the same
// groups. What each group means is unknown.
// @retail 0x6c4a0
void online_file_task_finished(long result, long task_index)
{
	switch (result)
	{
	case S_OK:
	case XONLINETASK_S_SUCCESS:
		pending_message_transfer_finished(_online_storage_done, task_index);
		break;
	case (long)k_online_error_out_of_memory:
	case (long)0x80150002:
	case (long)0x80150003:
	case (long)0x80150005:
	case (long)0x80150006:
	case (long)0x80150008:
		pending_message_transfer_finished(_online_storage_service_error_2, task_index);
		break;
	case (long)0x80150004:
	case (long)0x8015c002:
		pending_message_transfer_finished(_online_storage_service_error_3, task_index);
		break;
	case (long)0x8015c004:
	case (long)0x8015c007:
		pending_message_transfer_finished(_online_storage_service_error_5, task_index);
		break;
	case (long)0x8015c006:
	case (long)0x8015c008:
	case (long)0x8015c009:
		pending_message_transfer_finished(_online_storage_service_error_4, task_index);
		break;
	default:
		pending_message_transfer_finished(_online_storage_failed, task_index);
		break;
	}
}

/* Closes the slot's clan and clan member tasks. The helper and the two pragmas around it stand to match the
   original's code. */
#pragma inline_depth(0)
static __forceinline void online_controller_dispose_tasks(long controller)
{
	player_slot_dispose_online_tasks(controller);
}
#pragma inline_depth(255)

/* Looks up a task as online_task_try_get does, always in line. */
static __forceinline s_online_operation_record *online_task_lookup(long index)
{
	return online_task_try_get(index);
}

// Closes the controller's friends and clan tasks and removes its user from the logon.
// Removing the last user ends the logon. Returns the change-users task index or NONE if no task starts.
// @retail 0x6cc10
long __stdcall online_logon_remove_user(long controller)
{
	// Taking the address keeps the parameter on the stack, as in the original.
	long const *controller_reference = &controller;
	controller = *controller_reference;
	// Until a task starts, result is NONE and the comparisons below use it as such.
	long result = NONE;
	if (g_online_logon_task_index != result)
	{
		long friends_task_index = online_task_find(_online_task_type_friends_enumerate, controller);
		if (friends_task_index != result)
			online_task_close(friends_task_index);
		online_controller_dispose_tasks(controller);
		XONLINE_USER users[XONLINE_MAX_LOGON_USERS];
		memset(users, 0, sizeof(users));
		long count = 0;
		long i = 0;
		do
		{
			const s_player_slot &slot = g_player_slots[i];
			if (i != controller && (bool)slot.live)
			{
				users[i] = ((const s_player_slot_view *)&slot)->user;
				count++;
			}
			i++;
		} while (i < XONLINE_MAX_LOGON_USERS);
		if (count > 0)
		{
			long index = online_task_new_if_logged_on();
			s_online_operation_record *task = online_task_lookup(index);
			if (task)
			{
				online_disconnect_from_service_20();
				if (SUCCEEDED(XOnlineChangeLogonUsers(users, 0, (XONLINETASK_HANDLE *)&task->handle)))
				{
					task->flags = _online_task_started_flag;
					task->type = _online_task_type_change_users;
					task->controller_index = controller;
					result = index;
					goto done;
				}
				online_task_close(index);
			}
		}
		else
			online_logon_end();
	}
done:
	return result;
}
