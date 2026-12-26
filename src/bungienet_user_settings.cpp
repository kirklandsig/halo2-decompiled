// @flags /O2 /Gr
/* The settings that online storage keeps for a signed-in user, in the file bungienet_user.dat. The file is
   requested after the sign-in, and the access level in it is applied to the user's controller. */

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

/* the part of a request (s_pending_message_header) that the handlers read */
struct s_bungienet_user_request
{
	byte unknown00[0xe];
	short result;                   /* an e_pending_message_result */
	long controller_index;
};

typedef bool (__stdcall *bungienet_user_handler)(s_bungienet_user_request *request);

struct s_bungienet_user_handler
{
	long unknown00;
	bungienet_user_handler handler;
};

/* The access level in a player slot is 0 until a setting is known. */
enum
{
	k_unknown_access_level = 0,
	k_default_access_level = 1
};

extern s_pending_message_header g_bungienet_user_settings_request;

/* the downloaded file */
struct s_user_settings_payload
{
	dword header[4];
	long access_level;
	byte unknown14[0x300];
};
s_user_settings_payload g_bungienet_user_settings;

static inline s_player_slot_view *access_level_slot_get(long controller_index)
{
	return &((s_player_slot_view *)g_player_slots)[controller_index];
}

// Restores the default access level after failure and sends a session record only if the setting
// changes. Returning true tells the request code that the fallback succeeded.
// @retail 0x8c5b0
bool __stdcall bungienet_user_access_level_reset(s_bungienet_user_request *request)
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

/* The availability flag can also mark default data after a failed download. */
static inline bool bungienet_block_available(void)
{
	if (g_bungienet_user_settings_request.kind != _pending_request_kind_none &&
		(g_bungienet_user_settings_request.flags & _pending_request_has_data_flag))
		return true;
	return false;
}

/* The access level after a request that ended with an e_pending_message_result: the downloaded one if it succeeded
   and the data is there, the default otherwise. The original tests for the service's error by itself. */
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

/* Gives the controller the access level of a finished request and announces the change, if there is one. */
// @retail 0x8c5f0
bool __stdcall bungienet_user_access_level_apply(s_bungienet_user_request *request)
{
	short result = request->result;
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

/* The second handler applies the download result, including errors. On failure the request code
   then calls the first handler to supply the default. */
struct s_user_settings_definition
{
	long kind;                      /* an e_pending_request_kind */
	const wchar_t *filename;
	long version;
	s_bungienet_user_handler handlers[2];
};

s_user_settings_definition g_bungienet_user_settings_definition =
{
	_pending_request_kind_buffer, L"bungienet_user.dat", 1,
	{ {0, bungienet_user_access_level_reset}, {0, bungienet_user_access_level_apply} }
};
s_pending_message_header g_bungienet_user_settings_request =
{
	(dword)&g_bungienet_user_settings_definition, 0, 0, 1, 0, 0, NONE,
	{NONE, NONE, 0}, NONE, &g_bungienet_user_settings, sizeof(g_bungienet_user_settings)
};

static inline XUID *user_settings_identity(XONLINE_USER *user)
{
	XUID *result = 0;
	if (user)
		result = &user->xuid;
	return result;
}

/* the controller after index, or NONE after the last of the four */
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

/* requests the settings of a user, unless a request is under way */
static __forceinline void user_settings_request(long controller_index, XUID *identity)
{
	if (identity && g_bungienet_user_settings_request.state == _pending_request_state_idle)
	{
		g_bungienet_user_settings_request.flags &= ~(long)_pending_request_has_data_flag;
		pending_message_request_receive(&g_bungienet_user_settings_request, controller_index,
			*(s_pending_message_values *)identity, 0);
	}
}

// Requests the settings of each signed-in user who has no access level yet. A guest gets the default. There
// is one request for all, so while it runs other users get none.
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
