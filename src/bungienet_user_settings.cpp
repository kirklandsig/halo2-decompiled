// @flags /O2 /Gr
/* BUNGIENET_USER_SETTINGS.CPP: the settings bungie.net keeps for a signed-in
   user; each handler applies one to the user's controller (lane D) */

#include "base_definitions.h"
#include "globals.h"
#include "pending_messages.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>

/* what a handler is given */
struct s_bungienet_user_request
{
	byte unknown00[0xe];
	short kind;
	long controller_index;
};

typedef bool (__stdcall *bungienet_user_handler)(s_bungienet_user_request *request);

struct s_bungienet_user_handler
{
	long unknown00;
	bungienet_user_handler handler;
};

/* the controllers' state (g_player_slots, 0xc70 bytes each); this file reads only
   the voice setting at +0x204 */
struct s_controller_voice_view
{
	byte unknown000[0x204];
	long voice_setting;
	byte unknown208[0xc70 - 0x208];
};


/* The request header and its payload have separate lifetimes. */
extern s_pending_message_header g_bungienet_user_settings_request;
struct s_user_settings_payload
{
 dword header[4];
 long voice_setting;
 byte field_14[0x300];
};
s_user_settings_payload g_bungienet_user_settings;

void player_slot_send_session_record(long index);

static inline s_controller_voice_view *controller_voice_view_get(long controller_index)
{
	return &((s_controller_voice_view *)g_player_slots)[controller_index];
}

// @retail 0x8c5b0
bool __stdcall bungienet_user_voice_reset(s_bungienet_user_request *request)
{
	long controller_index = request->controller_index;
	s_controller_voice_view *controller = controller_voice_view_get(controller_index);
	long old_setting = controller->voice_setting;
	bool changed = false;
	if (old_setting != 1)
		changed = true;
	controller->voice_setting = 1;
	if (changed)
		player_slot_send_session_record(controller_index);
	return true;
}

static inline bool bungienet_block_available(void)
{
	if (g_bungienet_user_settings_request.kind != 0 && (g_bungienet_user_settings_request.flags & 2))
		return true;
	return false;
}

/* the voice setting a finished request leaves: the delivered block's when the request succeeded (kind 1) and the
   block is available, the default otherwise. Kind 6 has an arm of its own that takes the same default, and nothing
   else is left of it in retail: retail loads the kind into AX and compares it there (`mov ax, [ecx + 0xe]; cmp ax,
   1`), which needs a second test of the kind (with one test the load folds into the compare, 95 bytes for 98). Any
   second value gives the same bytes; retail does not show which one it was. */
static inline long bungienet_user_voice_setting(short kind)
{
	long setting;
	if (kind == 1 && bungienet_block_available())
		setting = g_bungienet_user_settings.voice_setting;
	else if (kind == 6)
		setting = 1;
	else
		setting = 1;
	return setting;
}

/* applies a finished request's voice setting to its controller and notifies when it changed */
// @retail 0x8c5f0
bool __stdcall bungienet_user_voice_apply(s_bungienet_user_request *request)
{
	short kind = request->kind;
	long controller_index = request->controller_index;
	long setting = bungienet_user_voice_setting(kind);
	s_controller_voice_view *controller = controller_voice_view_get(controller_index);
	long old_setting = controller->voice_setting;
	bool changed = false;
	if (setting != old_setting)
		changed = true;
	controller->voice_setting = setting;
	if (changed)
		player_slot_send_session_record(controller_index);
	return true;
}

struct s_user_settings_definition
{
 long kind;
 const wchar_t *filename;
 long version;
 s_bungienet_user_handler handlers[2];
};

s_user_settings_definition g_bungienet_user_settings_definition =
{
 1, L"bungienet_user.dat", 1,
 { {0, bungienet_user_voice_reset}, {0, bungienet_user_voice_apply} }
};
s_pending_message_header g_bungienet_user_settings_request =
{
 (dword)&g_bungienet_user_settings_definition, 0, 0, 1, 0, 0, NONE,
 {NONE, NONE, 0}, NONE, &g_bungienet_user_settings, sizeof(g_bungienet_user_settings)
};

bool pending_message_request_receive(s_pending_message_header *header, long controller,
 s_pending_message_values values, long value06);

static inline XUID *user_settings_identity(XONLINE_USER *user)
{
 XUID *result = 0;
 if (user) result = &user->xuid;
 return result;
}

static __forceinline long user_settings_next_controller(long index)
{
 long result;
 switch (index + 1)
 {
 case 0: result = 0; break;
 case 1: result = 1; break;
 case 2: result = 2; break;
 case 3: result = 3; break;
 default: result = NONE; break;
 }
 return result;
}

static __forceinline void user_settings_request(long controller, XUID *identity)
{
 if (identity && g_bungienet_user_settings_request.state == 0)
 {
  g_bungienet_user_settings_request.flags &= ~2;
  pending_message_request_receive(&g_bungienet_user_settings_request, controller,
   *(s_pending_message_values *)identity, 0);
 }
}

// Requests the stored settings of each signed-in user who has none yet; a guest gets the default.
// @retail 0x8c660
void bungienet_user_settings_request_all(void)
{
 XONLINE_USER users[4];
 memset(users, 0, sizeof(users));
 XONLINE_USER *signed_in = XOnlineGetLogonUsers();
 if (signed_in) memcpy(users, signed_in, sizeof(users));
 for (long controller = 0; controller != NONE; controller = user_settings_next_controller(controller))
 {
  HRESULT status = users[controller].hr;
  XUID *identity = user_settings_identity(&users[controller]);
  if (identity && identity->qwUserID && SUCCEEDED(status))
  {
   if (!XOnlineIsUserGuest(users[controller].xuid.dwUserFlags))
   {
    if (controller_voice_view_get(controller)->voice_setting == 0)
     user_settings_request(controller, user_settings_identity(&users[controller]));
   }
   else
   {
    s_controller_voice_view *slot = controller_voice_view_get(controller);
    long old_setting = slot->voice_setting;
    bool changed = false;
    if (old_setting != 1) changed = true;
    slot->voice_setting = 1;
    if (changed) player_slot_send_session_record(controller);
   }
  }

 }
}
