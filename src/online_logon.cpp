// @flags /O2 /arch:SSE /Gr
/* Signs players in to Xbox Live and out again: the logon with up to four users at once, the services it asks
   for, and what depends on the users, such as mute lists, passcodes and the presence that friends see. */

#include "transport_and_player_cache.h"

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include "online_tasks.h"
#include "online_presence.h"
#include "globals.h"
#include "session_channel_observer.h"
#include "network_configuration_records.h"
#include "pending_messages.h"

/* A service that the logon asks for. unknown04 says whether the logon fails without it; connect is set when
   the service was found. */
struct s_online_service
{
	DWORD service_id;
	long unknown04;
	bool connect;
};

#define k_online_service_count 13

/* the services of the logon; only the last, to which the upload servers for game results belong, is not
   required */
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
	{ 0x14, 1, false },
	{ 0x4d530064, 0, false },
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

/* the mute lists */
void online_mutelist_startup(long controller_index);
void online_mutelist_dispose(long controller_index);
void online_mutelist_get(long controller_index);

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

void online_presence_clear(XONLINE_USER *users);

// Tells how the logon went for its users: 2 if an account needs management, 1 if one has a message, else 0.
// @retail 0x6c6c0
long online_get_logon_users_status(void)
{
	XONLINE_USER users[XONLINE_MAX_LOGON_USERS];
	long status = 0;

	online_get_logon_users(users);
	for (long i = 0; i < XONLINE_MAX_LOGON_USERS; i++)
	{
		XONLINE_USER *const &user = &users[i];
		HRESULT hr = user->hr;
		if (user && user->xuid.qwUserID != 0 && hr != S_OK)
		{
			if (hr == XONLINE_S_LOGON_USER_HAS_MESSAGE)
				status = 1;
			else if (hr == XONLINE_E_LOGON_USER_ACCOUNT_REQUIRES_MANAGEMENT)
				return 2;
		}
	}
	return status;
}

// The same as online_get_logon_users_status, for a task that changed the users of the logon.
// @retail 0x6c750
long online_task_get_change_logon_status(s_online_operation_record *task)
{
	HRESULT results[XONLINE_MAX_LOGON_USERS];
	long status = 0;

	XOnlineChangeLogonUsersTaskGetResults((XONLINETASK_HANDLE)task->handle, results);
	for (long i = 0; i < XONLINE_MAX_LOGON_USERS; i++)
	{
		HRESULT hr = results[i];
		if (hr != S_OK)
		{
			if (hr == XONLINE_S_LOGON_USER_HAS_MESSAGE)
				status = 1;
			else if (hr == XONLINE_E_LOGON_USER_ACCOUNT_REQUIRES_MANAGEMENT)
				return 2;
		}
	}
	return status;
}

// @retail 0x6c7a0
void online_get_service_ids(DWORD *service_ids)
{
	for (long i = 0; i < k_online_service_count; i++)
		service_ids[i] = g_online_logon_service_table[i].service_id;
}

// Gets the accounts stored on the console and its memory units, and returns how many. users has room for 16.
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

// Gets the passcode key of a controller button, or 0 for a button that no passcode can use.
// @retail 0x6c850
byte online_passcode_from_button(byte button)
{
	switch (button)
	{
	case 2:
		return XONLINE_PASSCODE_GAMEPAD_X;
	case 3:
		return XONLINE_PASSCODE_GAMEPAD_Y;
	case 6:
		return XONLINE_PASSCODE_GAMEPAD_LEFT_TRIGGER;
	case 7:
		return XONLINE_PASSCODE_GAMEPAD_RIGHT_TRIGGER;
	case 8:
		return XONLINE_PASSCODE_DPAD_UP;
	case 9:
		return XONLINE_PASSCODE_DPAD_DOWN;
	case 10:
		return XONLINE_PASSCODE_DPAD_LEFT;
	case 11:
		return XONLINE_PASSCODE_DPAD_RIGHT;
	default:
		return 0;
	}
}

/* packs minutes into 0 to 126: exact below an hour, then in steps of 5 minutes up to 3 hours and of 10
   minutes up to 10 hours */
#define ENCODE_MINUTES(result, minutes) \
	if ((minutes) < 60) \
		(result) = (byte)(minutes); \
	else if ((minutes) < 180) \
		(result) = (byte)(((minutes) - 60) / 5 + 60); \
	else if ((minutes) < 600) \
		(result) = (byte)(((minutes) - 180) / 10 + 84); \
	else \
		(result) = 126

// Packs what friends are told about a player into 32 bits; online_friend_get_presence_status unpacks it. The
// time byte holds minutes_a, or minutes_b plus 127 when minutes_a is not positive. The multiplayer mode and
// the lobby privacy take the top four bits of the state byte, so they are set after it.
// @retail 0x6cf00
void online_presence_build(s_online_presence *presence, const s_online_presence_source *source)
{
	*(dword *)presence = 0;
	presence->magic = 0xfcf1;

	byte time = 0;
	if (source->minutes_a > 0)
	{
		ENCODE_MINUTES(time, source->minutes_a);
	}
	else if (source->minutes_b > 0)
	{
		ENCODE_MINUTES(time, source->minutes_b);
		time += 127;
	}
	presence->time = time;

	byte state = 0;
	switch (source->state)
	{
	case 1:
		state = 0;
		break;
	case 2:
		state = 4;
		break;
	case 3:
		state = 8;
		break;
	case 4:
		state = 12;
		break;
	case 5:
		state = 1;
		break;
	case 6:
		state = 3;
		break;
	}
	presence->state = state;
	presence->multiplayer_mode = source->multiplayer_mode;
	presence->lobby_privacy = source->lobby_privacy;
}

// Gets the last accepted game invite, which the start screen offers to join; false if there is none.
// @retail 0x6d210
bool online_get_accepted_game_invite(XONLINE_ACCEPTED_GAMEINVITE *invite)
{
	return SUCCEEDED(XOnlineFriendsGetAcceptedGameInvite(invite));
}

// Connects to service 20 (0x14) if the logon found it.
// @retail 0x6d220
void online_connect_to_service_20(void)
{
	bool connect = false;

	for (long i = 0; i < k_online_service_count; i++)
	{
		if (g_online_logon_service_table[i].service_id == 0x14)
			connect = g_online_logon_service_table[i].connect;
	}
	if (connect)
	{
		XONLINE_SERVICE_INFO info;
		if (SUCCEEDED(XOnlineGetServiceInfo(0x14, &info)))
			XNetConnect(info.serviceIP);
	}
}

extern bool g_online_logon_message_waiting;

// Signs a user in on a controller: starts a logon (task type 0), or adds the user to the users of the current
// one (type 1). Returns the task or NONE. Bit 5 of a player slot says that its user, at 0x470, is signed in.
// @retail 0x6c8b0
long online_logon_add_user(long controller, XONLINE_USER *user)
{
 long result = NONE;
 if (g_transport_globals.initialized && g_transport_globals.started)
 {
  if (g_online_logon_task_index == NONE)
  {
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
     task->flags = 1;
     task->type = 0;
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
   XONLINE_USER users[XONLINE_MAX_LOGON_USERS];
   memset(users, 0, sizeof(users));
   users[controller] = *user;
   for (long i = 0; i < XONLINE_MAX_LOGON_USERS; i++)
   {
    if (i != controller && (bool)((*(dword *)&g_player_slots[i] >> 5) & 1))
     users[i] = *(const XONLINE_USER *)((const byte *)&g_player_slots[i] + 0x470);
   }
   long index = online_task_new_if_logged_on();
   s_online_operation_record *task = online_task_try_get(index);
   if (task)
   {
    g_online_logon_message_waiting = false;
    online_connect_to_service_20();
    if (SUCCEEDED(XOnlineChangeLogonUsers(users, 0, (XONLINETASK_HANDLE *)&task->handle)))
    {
     task->flags = 1;
     task->type = 1;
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



/* the request that downloads the matchmaking playlists; laid out like s_pending_message_header */
struct s_game_variant_globals
{
 dword unknown0;
 union { dword flags; word request_flags; };
 word count;
 word state;
 long unknown0c;
 long unknown10;
 long values[3];
 long pending_index;
 void *data;
 long size;
 long capacity;
};
extern s_pending_message_header g_online_daily_message_request;
extern s_game_variant_globals g_matchmaking_hopper_request;
void __stdcall pending_message_finish(long index, long result);
void online_tasks_dispose_all(void);
void player_slot_clear_online_user(long index);
void bandwidth_estimate_recalculate(void);

// Ends the logon: cancels the downloads and the online tasks, clears the users of all player slots, stops the
// bandwidth control and calls the reset functions of the transport. The three online files (message of the
// day, playlists, network configuration) are marked as not there, so that the next logon requests them.
// @retail 0x6cb60
void online_logon_end(void)
{
 if (g_online_logon_task_index != NONE)
 {
  for (long i = 0; i < 32; i++)
   pending_message_finish(i, 13);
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
 g_online_daily_message_request.flags &= (word)~2;
 g_matchmaking_hopper_request.request_flags &= (word)~2;
 g_network_configuration_online_file.request_flags &= (word)~2;
}

void pending_message_transfer_finished(long status, long task_index);

// Turns the result code of an online file task into a status from 0 (success) to 5 and reports it to the
// request that the task was for.
// @retail 0x6c4a0
void online_file_task_finished(long result, long task_index)
{
 switch (result)
 {
 case 0:
 case 0x1500f0:
  pending_message_transfer_finished(0, task_index); break;
 case (long)0x8007000e:
 case (long)0x80150002:
 case (long)0x80150003:
 case (long)0x80150005:
 case (long)0x80150006:
 case (long)0x80150008:
  pending_message_transfer_finished(2, task_index); break;
 case (long)0x80150004:
 case (long)0x8015c002:
  pending_message_transfer_finished(3, task_index); break;
 case (long)0x8015c004:
 case (long)0x8015c007:
  pending_message_transfer_finished(5, task_index); break;
 case (long)0x8015c006:
 case (long)0x8015c008:
 case (long)0x8015c009:
  pending_message_transfer_finished(4, task_index); break;
 default:
  pending_message_transfer_finished(1, task_index); break;
 }
}

void player_slot_dispose_online_tasks(long index);

/* Written this way to match the original's code. */
#pragma inline_depth(0)
static __forceinline void online_controller_dispose_tasks(long controller)
{
 player_slot_dispose_online_tasks(controller);
}
#pragma inline_depth(255)

static __forceinline s_online_operation_record *online_task_lookup(long index)
{
 return online_task_try_get(index);
}

// Signs a user out: closes the tasks of the controller and takes the user out of the logon (task type 1), or
// ends the logon if nobody else is left. Returns the task or NONE.
// @retail 0x6cc10
long __stdcall online_logon_remove_user(long controller)
{
 long const *controller_reference = &controller;
 controller = *controller_reference;
 long result = NONE;
 if (g_online_logon_task_index != result)
 {
  long previous = online_task_find(3, controller);
  if (previous != result)
   online_task_close(previous);
  online_controller_dispose_tasks(controller);
  XONLINE_USER users[XONLINE_MAX_LOGON_USERS];
  memset(users, 0, sizeof(users));
  long count = 0;
  long i = 0;
  do
  {
   const s_player_slot &slot = g_player_slots[i];
   if (i != controller && (bool)((*(const dword *)&slot >> 5) & 1))
   {
    users[i] = *(const XONLINE_USER *)((const byte *)&slot + 0x470);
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
    online_connect_to_service_20();
    if (SUCCEEDED(XOnlineChangeLogonUsers(users, 0, (XONLINETASK_HANDLE *)&task->handle)))
    {
     task->flags = 1;
     task->type = 1;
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
