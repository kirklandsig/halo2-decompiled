// @flags /O2 /Gr
/* The settings that online storage keeps for a signed-in user, in the file bungienet_user.dat. The file is
   requested after the sign-in, and the access level in it, which an online playlist can require, is applied to the
   user's controller. */

#include "base_definitions.h"
#include "globals.h"
#include "pending_messages.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include "bungienet_user_settings.h"
#include "player_slots.h"
#include "player_slot_state.h"
#include "pending_message_requests.h"
#include "online_storage.h"

enum { k_bungienet_user_file_version = 1 };

extern s_pending_request g_bungienet_user_settings_request;

/* the downloaded file */
struct s_user_settings_payload
{
	s_online_file_header header;
	long access_level;
	byte unknown14[0x300];
};
s_user_settings_payload g_bungienet_user_settings;

static inline s_player_slot_view *access_level_slot_get(long controller_index)
{
	return &((s_player_slot_view *)g_player_slots)[controller_index];
}

// Restores the default access level after failure and returns true to tell the request code to accept
// the default and skip the usual retry. Sends a session record only if the level changes. The record gives the
// network session the details of the player slot, with the access level among them.
// @retail 0x8c5b0
bool __stdcall bungienet_user_access_level_reset(s_pending_request *request)
{
	long controller_index = request->controller_index;
	s_player_slot_view *slot = access_level_slot_get(controller_index);
	long old_level = slot->bungienet_user_level;
	bool changed = false;
	if (old_level != k_default_access_level)
		changed = true;
	slot->bungienet_user_level = k_default_access_level;
	if (changed)
		player_slot_send_session_record(controller_index);
	return true;
}

/* Tells whether the request has settings to read. Its kind must not be _pending_request_kind_none and its data
   flag must be set.
   The flag can also mark default data after a failed download. */
static inline bool bungienet_block_available(void)
{
	if (g_bungienet_user_settings_request.kind != _pending_request_kind_none &&
		(g_bungienet_user_settings_request.flags & _pending_request_has_data_flag))
		return true;
	return false;
}

/* Returns the access level that a finished request gives: the downloaded one after a success with data available,
   and otherwise the default. The original tests for service error 5 by itself even though it gives the same default
   as the other errors. */
static inline long bungienet_user_access_level(short result)
{
	long level;
	if (result == _pending_message_result_succeeded && bungienet_block_available())
		level = g_bungienet_user_settings.access_level;
	else if (result == _pending_message_result_service_error_5)
		level = k_default_access_level;
	else
		level = k_default_access_level;
	return level;
}

/* Applies the access level to the controller and returns true to accept the request result.
   A failed download gives the default level. Sends a session record only if the level changes. */
// @retail 0x8c5f0
bool __stdcall bungienet_user_access_level_apply(s_pending_request *request)
{
	short result = request->last_result;
	long controller_index = request->controller_index;
	long level = bungienet_user_access_level(result);
	s_player_slot_view *slot = access_level_slot_get(controller_index);
	long old_level = slot->bungienet_user_level;
	bool changed = false;
	if (level != old_level)
		changed = true;
	slot->bungienet_user_level = level;
	if (changed)
		player_slot_send_session_record(controller_index);
	return true;
}

/* The file and the functions that the request code calls. After an error it calls bungienet_user_access_level_apply,
   which applies the default level, and then bungienet_user_access_level_reset, which supplies the same default. */
s_online_file_definition g_bungienet_user_settings_definition =
{
	_online_storage_owner_user, L"bungienet_user.dat", k_bungienet_user_file_version, NULL,
	bungienet_user_access_level_reset, NULL, bungienet_user_access_level_apply
};
s_pending_request g_bungienet_user_settings_request =
{
	&g_bungienet_user_settings_definition, 0, 0, _pending_request_kind_buffer, _pending_request_state_idle, 0, 0, NONE,
	{NONE, NONE, 0}, NONE, &g_bungienet_user_settings, sizeof(g_bungienet_user_settings)
};

static inline XUID *user_settings_identity(XONLINE_USER *user)
{
	XUID *result = 0;
	if (user)
		result = &user->xuid;
	return result;
}

/* Returns the next controller index. NONE gives the first controller, and the last of the four gives NONE. */
static __forceinline long user_settings_next_controller(long index)
{
	long result;
	switch (index + 1)
	{
	case 0:
		result = 0;
		break;
	case 1:
		result = 1;
		break;
	case 2:
		result = 2;
		break;
	case 3:
		result = 3;
		break;
	default:
		result = NONE;
		break;
	}
	return result;
}

/* Requests the settings of a user, unless a request is under way. Clears the data flag first, because the
   request code skips the download while the flag marks an earlier downloaded file. */
static __forceinline void user_settings_request(long controller_index, XUID *identity)
{
	if (identity && g_bungienet_user_settings_request.state == _pending_request_state_idle)
	{
		g_bungienet_user_settings_request.flags &= ~_pending_request_has_data_flag;
		pending_message_request_receive(&g_bungienet_user_settings_request, controller_index,
			*(s_online_file_owner *)identity, 0);
	}
}

// Requests settings for signed-in users whose access level is still unknown. All controllers share one
// request, so once a download starts, the remaining account holders must wait for another call.
// Guests receive the default even while a download is running.
// @retail 0x8c660
void bungienet_user_settings_request_all(void)
{
	XONLINE_USER users[k_player_slot_count];
	memset(users, 0, sizeof(users));
	XONLINE_USER *signed_in = XOnlineGetLogonUsers();
	if (signed_in)
		memcpy(users, signed_in, sizeof(users));
	for (long controller_index = 0; controller_index != NONE; controller_index = user_settings_next_controller(controller_index))
	{
		HRESULT status = users[controller_index].hr;
		XUID *identity = user_settings_identity(&users[controller_index]);
		if (identity && identity->qwUserID && SUCCEEDED(status))
		{
			if (!XOnlineIsUserGuest(users[controller_index].xuid.dwUserFlags))
			{
				if (access_level_slot_get(controller_index)->bungienet_user_level == k_unknown_access_level)
					user_settings_request(controller_index, user_settings_identity(&users[controller_index]));
			}
			else
			{
				s_player_slot_view *slot = access_level_slot_get(controller_index);
				long old_level = slot->bungienet_user_level;
				bool changed = false;
				if (old_level != k_default_access_level)
					changed = true;
				slot->bungienet_user_level = k_default_access_level;
				if (changed)
					player_slot_send_session_record(controller_index);
			}
		}
	}
}
