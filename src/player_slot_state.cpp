// @flags /O1 /Oi /arch:SSE /Gr
/* The state of the four local player slots (g_player_slots), one per controller: the profile, the online user
   and their clan, what friends are told, and the record that the network session keeps of the player. This
   file also turns the controllers' input into menu events and asks for unplugged controllers. */

#include "saved_preferences.h"
#include "base_definitions.h"
#include "window_channels.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include "globals.h"
#include "input_gamepads.h"
#include "online_presence.h"
#include "dialog_screens.h"
#include "ui_widget_base.h"
#include "player_slot_sign_in.h"

#define MAXIMUM_CONTROLLERS 4

/* the profile of a slot (0x1e0 bytes), with the fields this file reads; it is the s_player_profile_settings
   of screen_widgets.h */
struct s_player_profile
{
	dword flags;
	dword is_default : 1;
	dword has_saved_campaign : 1;
	word name[32];
	char short_name[16];
	byte unknown058[0x5c - 0x58];
	long last_campaign_level;
	byte unknown060[0xe4 - 0x60];
	long last_playlist_index;
	byte unknown0e8[0xec - 0xe8];
	long keys[4]; /* the furthest campaign level reached on each difficulty, or NONE */
	byte unknown0fc[0x118 - 0xfc];
	dword appearance[4];
	byte unknown128[0x150 - 0x128];
	bool appear_offline;
	byte unknown151[0x1e0 - 0x151];
};

/* the controller settings in the slot's profile, at +0x114 of the slot. flag1 turns the vibration off, invert
   is the number of the button layout and look_mode that of the thumbstick layout */
struct s_controller_settings
{
	dword invert_look : 1;
	dword flag1 : 1;
	dword invert_flight_controls : 1;
	byte invert;
	byte look_mode;
	byte sensitivity;
	byte unknown007;
};

/* the clan of the slot's online user (0x6a2 bytes at +0x4e0); xuid is the clan's id, 0 without a clan */
#pragma pack(push, 2)
struct s_controller_identity
{
	XUID xuid;
	byte data[0x20];
	byte unknown2c[0x6a2 - 0x2c];
};
#pragma pack(pop)

/* a slot of g_player_slots. player_slots_update sets flag0 while the controller is plugged in, flag1 and
   flag2 for a memory unit in its first and second socket, and flag3 when the player can talk. active means
   that the slot has an online user, flag6 that the profile changed during a game and is not saved yet.
   team_roster_entry is the online user's membership in the clan */
struct s_controller
{
	dword flag0 : 1;
	dword flag1 : 1;
	dword flag2 : 1;
	dword flag3 : 1;
	dword signed_in : 1;
	dword active : 1;
	dword flag6 : 1;
	long session_user;
	dword xuid[3];
	long unknown014;
	s_player_profile profile;
	long profile_index;
	long team;
	long handicap;
	long bungienet_user_level;
	byte unknown208[0x46c - 0x208];
	bool betrayal_limit_reached;
	bool has_new_messages;
	byte unknown46e[2];
	XONLINE_USER user;
	s_controller_identity identity;
	byte team_roster_entry[0xc14 - 0xb82];
	long team_task;
	long member_task;
	word name[32];
	dword presence;
	dword notification_flags;
	bool has_session;
	bool notification_dirty;
	byte session_id[8];
	byte unknownc6e[2];
};

inline s_controller *controller_get(long index)
{
	return (s_controller *)&g_player_slots[index];
}

inline long controller_next(long index)
{
	long next = NONE;

	if (index >= 0 && index < MAXIMUM_CONTROLLERS - 1)
	{
		next = index + 1;
	}
	return next;
}

/* the id of the dialog that asks the player to plug this controller in again */
__forceinline long controller_dialog_id(long index)
{
	long id;

	switch (index)
	{
	case 0:
		id = 0x1c;
		break;
	case 1:
		id = 0x1d;
		break;
	case 2:
		id = 0x1e;
		break;
	default:
		id = 0x1f;
		break;
	}
	return id;
}

/* the flags of an online user id, as bits; guest_number is 0 for a user with an account of their own */
struct s_online_user_flags
{
	dword guest_number : 2;
	dword unknown2 : 14;
	dword voice_not_allowed : 1;
};

inline XUID const *online_user_get_xuid(XONLINE_USER const *user)
{
	XUID const *xuid = NULL;

	if (user)
	{
		xuid = &user->xuid;
	}
	return xuid;
}

inline char const *online_user_get_gamertag(XONLINE_USER const *user)
{
	char const *gamertag = "";

	if (user)
	{
		gamertag = user->szGamertag;
	}
	return gamertag;
}

struct s_controller_input_globals
{
	short last_direction[MAXIMUM_CONTROLLERS][2];
	dword last_time[MAXIMUM_CONTROLLERS];
	bool active[MAXIMUM_CONTROLLERS];
};

s_controller_input_globals g_controller_menu_directions;

long player_slot_iterate_next(long value);
void online_task_close(long task_index);
void network_session_interface_clear_user(long index);
void online_get_logon_users(XONLINE_USER *users);
bool online_is_logged_on();
void online_set_notification_state(const XNKID *session_id, DWORD user_index, BYTE *state_data, DWORD state_flags);
void unicode_string_copy(word *destination, const word *source, long maximum_count);
void unicode_string_snprintf(word *buffer, long maximum_count, const word *format, ...);

/* the record the session keeps of each local player (player_configuration_checks.cpp) */
struct s_profile_record
{
	word name[0x20];
	dword appearance[4];
	byte identity_data[0x20];
	XUID identity_xuid;
	char team;
	char handicap;
	char value7e;
	char value7f;
	char has_reached_betrayal_limit;
	char voice_setting;
	byte unknown82[2];
	long value84;
	short value88;
	short value8a;
	long value8c;
};

void player_configuration_reset(s_profile_record *record);
bool network_session_interface_get_user_properties(long index, long *unknown10, byte *properties, long *unknowna4);
void network_session_interface_set_user_properties(long index, long unknown10, const byte *properties, long unknowna4);
void network_session_interface_set_user_xuid(long index, const XUID *xuid);
dword voice_get_player_flags(long unknown14);
void ui_definition_get_string(long string_handle, word *buffer);
long __stdcall network_session_interface_allocate_user(dword *xuid);

/* gets the slot's user id and the record the session should have of its player: the present record, with the
   slot's name, colors, clan, ranks and team written over it. Either pointer may be NULL. The team is limited
   to 0 to 16, or NONE */
// @retail 0x18fd94
void player_slot_get_session_record(long index, dword *xuid, s_profile_record *record)
{
	s_controller *controller = controller_get(index);
	bool valid = controller->session_user >= 0 && controller->session_user < MAXIMUM_CONTROLLERS;

	if (xuid)
	{
		memcpy(xuid, controller->xuid, sizeof(controller->xuid));
	}
	if (record)
	{
		long unknown10;
		long unknowna4;
		long team;

		player_configuration_reset(record);
		if (!valid || !network_session_interface_get_user_properties(controller->session_user, &unknown10, (byte *)record, &unknowna4))
		{
			player_configuration_reset(record);
		}
		unicode_string_copy(record->name, controller->name, 0x20);
		memcpy(record->appearance, controller->profile.appearance, sizeof(record->appearance));
		if (controller->identity.xuid.qwUserID != 0)
		{
			record->identity_xuid = controller->identity.xuid;
			memcpy(record->identity_data, controller->identity.data, sizeof(record->identity_data));
		}
		else
		{
			memset(&record->identity_xuid, 0, sizeof(record->identity_xuid));
			memset(record->identity_data, 0, sizeof(record->identity_data));
		}
		record->handicap = (char)controller->handicap;
		record->has_reached_betrayal_limit = controller->betrayal_limit_reached;
		record->voice_setting = (char)controller->bungienet_user_level;
		team = controller->team;
		if (team == NONE)
		{
			record->team = (char)team;
		}
		else
		{
			if (team < 0)
				team = 0;
			else if (team > 16)
				team = 16;
			record->team = (char)team;
		}
	}
}

/* sends the slot's record to the session, if the slot has a session user */
// @retail 0x18fe9e
void player_slot_send_session_record(long index)
{
	s_controller *controller = controller_get(index);

	if (controller->session_user != NONE)
	{
		s_profile_record record;
		dword xuid[3];

		player_slot_get_session_record(index, xuid, &record);
		network_session_interface_set_user_properties(controller->session_user, index, (byte *)&record, voice_get_player_flags(index));
	}
}

/* player_slots.cpp */
void player_slot_get_profile(long index, s_player_profile *profile, long *profile_index);

/* the name that screen_widgets.h has for s_player_profile */
struct s_player_profile_settings;
void __stdcall player_game_store_profile(long player, long profile_index, s_player_profile_settings *settings, long flags);

void __stdcall player_slot_change_profile(long controller, s_player_profile *profile, long profile_index);
void window_manager_dispatch_controller_event(s_controller_event *event);
bool __stdcall window_manager_is_controller_required(long controller);
bool player_profile_store(long profile_index, s_player_profile *profile);
long online_teams_enumerate(long index, XUID const *xuid);

/* saved_game_profile_references.cpp */
void saved_game_forget_profile_index(long handle);

/* clears the slot's profile, so that the slot is no longer signed in, and lets go of the profile's file */
// @retail 0x18fc08
void player_slot_clear_profile(long index)
{
	s_controller *controller = controller_get(index);

	if (controller->signed_in)
	{
		if (controller->profile_index != NONE)
			saved_game_forget_profile_index(controller->profile_index);
		memset(&controller->profile, 0, sizeof(controller->profile));
		controller->signed_in = false;
		controller->profile_index = NONE;
	}
}

/* sets the slot's name to the gamertag of its online user (numbered for a guest), else to the name of its
   profile, and sends the record with it to the session */
// @retail 0x190eb3
void player_slot_update_name(long index)
{
	s_controller *controller = controller_get(index);

	if (TEST_FIELD_BIT(controller_get(index)->active))
	{
		XONLINE_USER *user = &controller->user;
		XUID const *xuid = online_user_get_xuid(user);

		if (xuid->dwUserFlags & 3)
		{
			long guest_number = (char)online_user_get_xuid(user)->dwUserFlags & 3;
			word format[0x100];

			format[0] = 0;
			ui_definition_get_string(0x2d000231, format);
			unicode_string_snprintf(controller->name, 0x20, format, (short)guest_number, online_user_get_gamertag(user));
		}
		else
		{
			unicode_string_snprintf(controller->name, 0x20, (const word *)L"%hs", online_user_get_gamertag(user));
		}
	}
	else if (TEST_FIELD_BIT(controller_get(index)->signed_in))
	{
		unicode_string_copy(controller->name, controller->profile.name, 0x20);
	}
	else
	{
		controller->name[0] = 0;
	}
	player_slot_send_session_record(index);
}

// Marks whether the slot has an online user, and renames the slot when it no longer has one.
// @retail 0x190074
void player_slot_set_online(long index, bool active)
{
	s_controller *controller = controller_get(index);

	if (active)
		controller->active = true;
	else
		controller->active = false;
	if (!active)
		player_slot_update_name(index);
}

/* puts an online user on the slot: the slot takes the user's name, and its session user, which is added when
   there is none, takes the user's id */
// @retail 0x18fee9
void player_slot_set_online_user(XONLINE_USER const *user, long index)
{
	s_controller *controller = controller_get(index);

	controller->user = *user;
	player_slot_update_name(index);
	if (controller->session_user == NONE)
	{
		controller->session_user = network_session_interface_allocate_user(controller->xuid);
	}
	memcpy(controller->xuid, online_user_get_xuid(&controller->user), sizeof(controller->xuid));
	network_session_interface_set_user_xuid(controller->session_user, (XUID const *)controller->xuid);
}

// Writes the gamertag into the slot's profile, if that is saved in a file and is not the default profile.
// @retail 0x190001
void player_slot_remember_gamertag(long index, char const *name)
{
	if (TEST_FIELD_BIT(controller_get(index)->signed_in) && !TEST_FIELD_BIT(controller_get(index)->profile.is_default))
	{
		s_player_profile profile;
		long profile_index;

		player_slot_get_profile(index, &profile, &profile_index);
		if (profile_index != NONE)
		{
			strncpy(profile.short_name, name, 16);
			profile.short_name[15] = 0;
			player_slot_change_profile(index, &profile, profile_index);
		}
	}
}

/* tells whether the slot's online user is a guest of another account */
// @retail 0x1900a5
bool player_slot_is_guest(long index)
{
	XUID const *xuid = online_user_get_xuid(&controller_get(index)->user);
	bool guest = XOnlineIsUserGuest(xuid->dwUserFlags);

	return guest;
}

// Counts the slots with an online user that is not a guest.
// @retail 0x1900be
short player_slots_count_online_accounts(void)
{
	long count = 0;
	long index;

	for (index = 0; index != NONE; index = controller_next(index))
	{
		if (TEST_FIELD_BIT(controller_get(index)->active) && !player_slot_is_guest(index))
		{
			count++;
		}
	}
	return (short)count;
}

// Counts the other slots whose online user belongs to this slot's account.
// It is 0 when this slot is itself a guest.
// @retail 0x1900ff
short player_slot_count_guests(long controller)
{
	short count = 0;

	if (!player_slot_is_guest(controller))
	{
		long index;

		for (index = 0; index != NONE; index = controller_next(index))
		{
			if (index != controller)
			{
				s_controller *other = controller_get(index);

				if (TEST_FIELD_BIT(controller_get(index)->active))
				{
					XUID const *a = online_user_get_xuid(&controller_get(controller)->user);
					XUID const *b = online_user_get_xuid(&other->user);

					if (a && b && a->qwUserID == b->qwUserID)
					{
						count++;
					}
				}
			}
		}
	}
	return count;
}

void player_slot_sign_out(long controller);

// Signs out every other slot that is a guest of this slot's account.
// @retail 0x190186
void player_slot_sign_out_guests(long controller)
{
	if (!player_slot_is_guest(controller))
	{
		long index;

		for (index = 0; index != NONE; index = player_slot_iterate_next(index))
		{
			if (index != controller)
			{
				s_controller *other = controller_get(index);

				if (TEST_FIELD_BIT(controller_get(index)->active))
				{
					XUID const *a = online_user_get_xuid(&controller_get(controller)->user);
					XUID const *b = online_user_get_xuid(&other->user);

					if (a && b && a->qwUserID == b->qwUserID)
					{
						player_slot_sign_out(index);
					}
				}
			}
		}
	}
}

// Gets a mask of the slots that are signed in with a profile.
// @retail 0x1901fc
word player_slots_signed_in_mask(void)
{
	dword mask = 0;
	long index;

	for (index = 0; index != NONE; index = player_slot_iterate_next(index))
	{
		if (TEST_FIELD_BIT(controller_get(index)->signed_in))
		{
			mask |= 1 << index;
		}
	}
	return (word)mask;
}

// Gets a mask of the slots that have an online user.
// @retail 0x19022f
word player_slots_online_mask(void)
{
	dword mask = 0;
	long index;

	for (index = 0; index != NONE; index = player_slot_iterate_next(index))
	{
		if (TEST_FIELD_BIT(controller_get(index)->active))
		{
			mask |= 1 << index;
		}
	}
	return (word)mask;
}

// Tells whether any of the four slots has an online user.
// @retail 0x19028d
bool player_slots_has_online_user(void)
{
	bool result = false;
	long index;

	for (index = 0; index != NONE; index = controller_next(index))
	{
		if (TEST_FIELD_BIT(controller_get(index)->active))
		{
			result = true;
			break;
		}
	}
	return result;
}

// Gets the name of the slot's player, or NULL if the slot is not signed in.
// @retail 0x1902c1
word *player_slot_get_name(long index)
{
	word *result = NULL;

	if (TEST_FIELD_BIT(controller_get(index)->signed_in))
	{
		result = controller_get(index)->name;
	}
	return result;
}

// Gets the matchmaking playlist the slot's profile remembers as chosen last, or NONE.
// @retail 0x1902de
long player_slot_get_last_playlist(long index)
{
	long result = NONE;

	if (TEST_FIELD_BIT(controller_get(index)->signed_in))
	{
		result = controller_get(index)->profile.last_playlist_index;
	}
	return result;
}

// Remembers the chosen matchmaking playlist in the slot's profile.
// @retail 0x1902fc
void player_slot_set_last_playlist(long index, long value)
{
	if (TEST_FIELD_BIT(controller_get(index)->signed_in))
	{
		s_player_profile profile;
		long profile_index;

		player_slot_get_profile(index, &profile, &profile_index);
		profile.last_playlist_index = value;
		player_slot_change_profile(index, &profile, profile_index);
	}
}

// Builds what friends are told the slot's player is doing, and marks it to be sent if it changed. unknown08
// is the multiplayer mode and unknown04 the lobby privacy of s_online_presence_source, which lists the
// states.
// @retail 0x19034d
void player_slot_set_presence(long index, long state, long unknown08, long unknown04, short minutes_a, short minutes_b)
{
	s_controller *controller = controller_get(index);

	if (TEST_FIELD_BIT(controller_get(index)->active))
	{
		s_online_presence_source source;
		s_online_presence presence;
		s_online_presence *built = &presence;

		memset(&source, 0, sizeof(source));
		source.state = state;
		source.minutes_a = minutes_a;
		source.minutes_b = minutes_b;
		source.multiplayer_mode = unknown08;
		source.lobby_privacy = unknown04;
		online_presence_build(built, &source);
		if (memcmp(&controller->presence, built, sizeof(controller->presence)) != 0)
		{
			controller->presence = *(dword *)&presence;
			controller->notification_dirty = true;
		}
	}
}

// Remembers the campaign level chosen last in the slot's profile.
// @retail 0x1903c2
void player_slot_set_campaign_level(long index, long value)
{
	if (value != NONE)
	{
		s_player_profile profile;
		long profile_index;

		player_slot_get_profile(index, &profile, &profile_index);
		if (profile_index != NONE && profile.last_campaign_level != value)
		{
			profile.last_campaign_level = value;
			player_slot_change_profile(index, &profile, profile_index);
		}
	}
}

// Remembers the campaign level chosen last in every slot's profile and in the global preferences.
// @retail 0x19040d
void player_slots_set_campaign_level(long value)
{
	long index;

	for (index = 0; index != NONE; index = controller_next(index))
	{
		player_slot_set_campaign_level(index, value);
	}
	global_preferences_globals.current.last_campaign_level = value;
	global_preferences_globals.dirty = true;
}

/* notes in the slot's profile that the campaign level value was reached on the difficulty kind, if it is
   further than the level noted there */
// @retail 0x19043f
void player_slot_raise_level_reached(long index, long kind, long value)
{
	if (value != NONE)
	{
		s_player_profile profile;
		long profile_index;

		player_slot_get_profile(index, &profile, &profile_index);
		if (profile_index != NONE && profile.keys[kind] < value)
		{
			profile.keys[kind] = value;
			player_slot_change_profile(index, &profile, profile_index);
		}
	}
}

// Notes in the slot's profile that it holds a saved campaign game.
// @retail 0x19048c
void player_slot_mark_campaign_saved(long index)
{
	s_player_profile profile;
	long profile_index;

	player_slot_get_profile(index, &profile, &profile_index);
	if (profile_index != NONE)
	{
		profile.has_saved_campaign = true;
		player_slot_change_profile(index, &profile, profile_index);
	}
}

// Tells whether the slot's profile holds a saved campaign game.
// @retail 0x1904cb
bool player_slot_has_saved_campaign(long index)
{
	s_player_profile profile;
	long profile_index;
	bool result = false;

	player_slot_get_profile(index, &profile, &profile_index);
	if (profile_index != NONE)
	{
		result = TEST_FIELD_BIT(profile.has_saved_campaign);
	}
	return result;
}

// Gets the campaign level the slot's profile remembers as chosen last, or 1 without a profile.
// @retail 0x1904ff
long player_slot_get_campaign_level(long index)
{
	s_player_profile profile;
	long profile_index;
	long result = 1;

	player_slot_get_profile(index, &profile, &profile_index);
	if (profile_index != NONE)
	{
		result = profile.last_campaign_level;
	}
	return result;
}

void player_profile_get_highest_key(s_player_profile *profile, long *best_key, long *best_index);

/* gets the furthest campaign level in the slot's profile (best_key) and the difficulty it was reached on
   (best_index); NONE and 1 without a saved profile */
// @retail 0x19052c
void player_slot_get_furthest_level(long index, long *best_key, long *best_index)
{
	s_player_profile profile;
	long profile_index;

	player_slot_get_profile(index, &profile, &profile_index);
	if (profile_index != NONE)
	{
		player_profile_get_highest_key(&profile, best_key, best_index);
	}
	else
	{
		*best_key = NONE;
		*best_index = 1;
	}
}

/* gets the furthest campaign level in the profiles of all signed in slots, or NONE */
// @retail 0x190565
long player_slots_get_furthest_level(void)
{
	long best = NONE;
	long index;

	for (index = 0; index != NONE; index = controller_next(index))
	{
		if (TEST_FIELD_BIT(controller_get(index)->signed_in))
		{
			long key;
			long key_index;

			player_slot_get_furthest_level(index, &key, &key_index);
			if (key > best)
			{
				best = key;
			}
		}
	}
	return best;
}

bool transport_is_started(void);
c_ui_screen *window_manager_open_channel_3_screen(word user_flags, long load);
c_ui_screen *__stdcall profile_mode_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall profile_mode_screen_load_online(s_screen_parameters *parameters);

// Opens the screen where the player chooses a profile, or a dialog when online play is required and the
// network is not running. With flag set, the chosen profile is signed in online too.
// @retail 0x1905bf
void player_slot_open_profile_screen(long controller, bool flag)
{
	if (g_window_manager.requires_online_play && !transport_is_started())
	{
		dialog_ok_show(1, 0x33, 4, player_slots_signed_in_mask(), 0, 0);
	}
	else
	{
		window_manager_open_channel_3_screen(1 << controller, (long)(flag ? profile_mode_screen_load_online : profile_mode_screen_load));
	}
}

short player_slot_count_active(void);
bool player_profile_load(long file_index, s_player_profile_settings *settings);
void global_preferences_set_profile_name(long index, wchar_t const *name);
c_ui_screen *__stdcall online_open_account_picker(s_screen_parameters *parameters);

/* signs the slot in with a saved profile. While the console is logged on, or when the network is running and
   no slot is signed in yet, it opens the screen that chooses the online account instead */
// @retail 0x19060a
void player_slot_sign_in_profile(long controller, long profile_index)
{
	bool select;
	s_player_profile_settings settings;
	s_player_slot_profile *slot;

	if (online_is_logged_on() || (transport_is_started() && !player_slot_count_active()))
		select = true;
	else
		select = false;
	slot = player_slot_profile_get(controller);
	player_profile_load(profile_index, &settings);
	slot->initialize(controller);
	slot->set_profile_index(profile_index);
	global_preferences_set_profile_name(controller, (wchar_t const *)settings.name);
	if (select)
	{
		s_screen_parameters parameters;

		parameters.field_c = 0;
		screen_parameters_initialize((s_message *)&parameters, 6, 0, 1 << controller, 3, 4, (long)online_open_account_picker);
		parameters.load(&parameters);
	}
	else
	{
		slot->sign_in(NULL);
	}
}

__forceinline bool logon_user_voice_allowed(long index)
{
	XONLINE_USER users[XONLINE_MAX_LOGON_USERS];
	XONLINE_USER *user;

	online_get_logon_users(users);
	user = &users[index];
	if (user && (user->xuid.qwUserID != 0) && !XOnlineIsUserGuest(user->xuid.dwUserFlags) && !TEST_FIELD_BIT(((s_online_user_flags *)&user->xuid.dwUserFlags)->voice_not_allowed))
	{
		return true;
	}
	return false;
}

void online_logon_end(void);
void session_lobby_leave_both(bool close);

/* ends the logon, signs every slot out and leaves both network sessions */
// @retail 0x1906b4
void player_slots_sign_out_all(void)
{
	long index;

	online_logon_end();
	for (index = 0; index != NONE; index = player_slot_iterate_next(index))
	{
		player_slot_sign_out(index);
	}
	session_lobby_leave_both(false);
}

// Tells whether the slot's account may use voice, or the game is on a system link.
// @retail 0x1906da
bool player_slot_can_use_voice(long index)
{
	bool session_lobby_is_system_link(void);

	if (session_lobby_is_system_link())
	{
		return true;
	}
	else if (logon_user_voice_allowed(index))
	{
		return true;
	}
	else
	{
		return false;
	}
}

// Drops what is known of the slot's clan and asks the online service for it again; player_slots_update takes
// the answer.
// @retail 0x190728
void player_slot_refresh_clan(long index)
{
	s_controller *controller = controller_get(index);

	if (controller->team_task != NONE)
	{
		online_task_close(controller->team_task);
		controller->team_task = NONE;
	}
	if (controller->member_task != NONE)
	{
		online_task_close(controller->member_task);
		controller->member_task = NONE;
	}
	memset(&controller->identity, 0, sizeof(controller->identity));
	memset(controller->team_roster_entry, 0, sizeof(controller->team_roster_entry));
	if (TEST_FIELD_BIT(controller_get(index)->active) && !player_slot_is_guest(index))
	{
		controller->team_task = online_teams_enumerate(index, online_user_get_xuid(&controller->user));
	}
}

inline bool controller_button_is_repeating(byte frames_down, word msec_down);

// Tells whether a button was pressed in this frame or has been held for at least 250 milliseconds.
// @retail 0x1907bf
bool controller_button_is_repeating(byte frames_down, word msec_down)
{
	bool result = false;

	if (frames_down == 1 || msec_down >= 250)
	{
		result = true;
	}
	return result;
}

PRIVATE __forceinline long controller_direction_magnitude(short value)
{
	return value >= 0 ? value : -value;
}

PRIVATE __forceinline long controller_direction_sign(short value)
{
	if (value == 0)
		return 0;
	return value >= 0 ? 1 : -1;
}

// Sends a menu event for a held direction when it is new, and again 250 milliseconds after the last one. A
// direction counts from 0x7332 on, which is 90% of the full range of 0x7fff. The event types are 1 up,
// 2 left, 3 down and 4 right; value tells what the direction comes from (controllers_update_menu_input).
// @retail 0x190a3d
void controller_send_direction_event(long controller, short *direction, dword time, long value)
{
	if (direction[0] == 0 && direction[1] == 0)
	{
		g_controller_menu_directions.last_time[controller] = 0;
	}
	else
	{
		short x = direction[0];

		if ((controller_direction_magnitude(x) >= 0x7332 && controller_direction_magnitude(g_controller_menu_directions.last_direction[controller][0]) < 0x7332) ||
			(controller_direction_magnitude(direction[1]) >= 0x7332 && controller_direction_magnitude(g_controller_menu_directions.last_direction[controller][1]) < 0x7332) ||
			time - g_controller_menu_directions.last_time[controller] >= 250)
		{
			s_controller_event event;

			event.controller = controller;
			event.value = value;
			event.amount = NONE;
			if (controller_direction_magnitude(x) >= 0x7332)
			{
				event.type = controller_direction_sign(x) > 0 ? 4 : 2;
			}
			else
			{
				short y = direction[1];
				if (controller_direction_magnitude(y) < 0x7332)
				{
					goto done;
				}
				event.type = controller_direction_sign(y) <= 0 ? 3 : 1;
			}
			window_manager_dispatch_controller_event(&event);
			g_controller_menu_directions.last_time[controller] = time;
		}
	}
done:
	*(dword *)g_controller_menu_directions.last_direction[controller] = *(dword *)direction;
}

// Sends a menu event of type 5 for a pressed button. The event's value is the button's own number; the switch
// is written this way to match the original's code.
// @retail 0x190b65
void controller_send_button_event(long controller, byte button)
{
	s_controller_event event;

	event.type = 5;
	event.controller = controller;
	switch (button)
	{
	case 0:
		event.value = 0;
		break;
	case 1:
		event.value = 1;
		break;
	case 2:
		event.value = 2;
		break;
	case 3:
		event.value = 3;
		break;
	case 4:
		event.value = 4;
		break;
	case 5:
		event.value = 5;
		break;
	case 6:
		event.value = 6;
		break;
	case 7:
		event.value = 7;
		break;
	case 12:
		event.value = 12;
		break;
	case 13:
		event.value = 13;
		break;
	case 14:
		event.value = 14;
		break;
	case 15:
		event.value = 15;
		break;
	default:
		__assume(0);
	}
	event.amount = 0xff;
	window_manager_dispatch_controller_event(&event);
}

// Turns new button presses and stick or pad directions of the four controllers into menu events. The first
// new button press ends the update, so there is at most one button event at a time. The numbers of the inputs
// are 0 to 7 for the analog buttons, 8 to 11 for the pad's up, down, left and right, 12 to 15 for the other
// digital buttons and 16 for the stick. time is in milliseconds.
// @retail 0x1907d6
void controllers_update_menu_input(dword time)
{
	long controller;

	for (controller = 0; controller != NONE; controller = controller_next(controller))
	{
		s_input_controller_sample const *state;

		if (!g_input_globals.gamepads[(short)controller])
		{
			continue;
		}
		state = input_current_buttons_and_sticks(controller);
		if (!state)
		{
			continue;
		}

		long value = 16;
		short direction[2] = { 0 };

		if (state->analog_button_frames_down[0] == 1)
		{
			controller_send_button_event(controller, 0);
			return;
		}
		if (state->analog_button_frames_down[1] == 1)
		{
			controller_send_button_event(controller, 1);
			return;
		}
		if (state->analog_button_frames_down[2] == 1)
		{
			controller_send_button_event(controller, 2);
			return;
		}
		if (state->analog_button_frames_down[3] == 1)
		{
			controller_send_button_event(controller, 3);
			return;
		}
		if (state->analog_button_frames_down[4] == 1)
		{
			controller_send_button_event(controller, 4);
			return;
		}
		if (state->analog_button_frames_down[5] == 1)
		{
			controller_send_button_event(controller, 5);
			return;
		}
		if (state->button_frames_down[4] == 1)
		{
			controller_send_button_event(controller, 12);
			return;
		}
		if (state->button_frames_down[5] == 1)
		{
			controller_send_button_event(controller, 13);
			return;
		}
		if (state->analog_button_frames_down[6] == 1)
		{
			controller_send_button_event(controller, 6);
			return;
		}
		if (state->analog_button_frames_down[7] == 1)
		{
			controller_send_button_event(controller, 7);
			return;
		}
		if (state->button_frames_down[6] == 1)
		{
			controller_send_button_event(controller, 14);
			return;
		}
		if (state->button_frames_down[7] == 1)
		{
			controller_send_button_event(controller, 15);
			return;
		}

		if (state->thumbsticks[0] != 0 || state->thumbsticks[1] != 0)
		{
			short x = state->thumbsticks[0];
			direction[0] = controller_direction_magnitude(x) >= 0x7332 ? x : 0;
			short y = state->thumbsticks[1];
			direction[1] = controller_direction_magnitude(y) >= 0x7332 ? y : 0;
		}
		if (direction[0] == 0 && direction[1] == 0)
		{
			bool pressed = true;

			if (controller_button_is_repeating(state->button_frames_down[3], state->button_msec_down[3]))
			{
				direction[0] = 1;
				direction[1] = 0;
				value = 11;
			}
			else if (controller_button_is_repeating(state->button_frames_down[2], state->button_msec_down[2]))
			{
				direction[0] = -1;
				direction[1] = 0;
				value = 10;
			}
			else if (controller_button_is_repeating(state->button_frames_down[0], state->button_msec_down[0]))
			{
				direction[1] = 1;
				value = 8;
				direction[0] = 0;
			}
			else if (controller_button_is_repeating(state->button_frames_down[1], state->button_msec_down[1]))
			{
				direction[1] = -1;
				value = 9;
				direction[0] = 0;
			}
			else
			{
				pressed = false;
			}
			if (pressed)
			{
				direction[0] *= 0x7fff;
				direction[1] *= 0x7fff;
			}
		}
		if (direction[0] != 0 || direction[1] != 0)
		{
			controller_send_direction_event(controller, direction, time, value);
			g_controller_menu_directions.active[controller] = true;
		}
		else if (g_controller_menu_directions.active[controller])
		{
			controller_send_direction_event(controller, direction, time, value);
			g_controller_menu_directions.active[controller] = false;
		}
	}
}

// Closes the online tasks that look up the slot's clan and its members.
// @retail 0x190d0a
void player_slot_dispose_online_tasks(long index)
{
	s_controller *controller = controller_get(index);

	if (controller)
	{
		if (controller->team_task != NONE)
		{
			online_task_close(controller->team_task);
			controller->team_task = NONE;
		}
		if (controller->member_task != NONE)
		{
			online_task_close(controller->member_task);
			controller->member_task = NONE;
		}
	}
}

// Clears the slot's online user, clan and presence, and goes back to the profile's name.
// @retail 0x190da5
void player_slot_clear_online_user(long index)
{
	s_controller *controller = controller_get(index);

	controller->active = false;
	controller->bungienet_user_level = 0;
	controller->betrayal_limit_reached = false;
	controller->has_new_messages = false;
	memset(&controller->user, 0, sizeof(controller->user));
	memset(&controller->identity, 0, sizeof(controller->identity));
	memset(controller->team_roster_entry, 0, sizeof(controller->team_roster_entry));
	player_slot_dispose_online_tasks(index);
	controller->notification_dirty = false;
	memset(&controller->presence, 0, sizeof(controller->presence));
	controller->has_session = false;
	memset(controller->session_id, 0, sizeof(controller->session_id));
	memcpy(controller->name, controller->profile.name, sizeof(controller->name));
}

// Signs the slot out: clears its online user, session user, profile and name.
// @retail 0x190d4b
void player_slot_sign_out(long index)
{
	s_controller *controller = controller_get(index);

	player_slot_clear_online_user(index);
	if (controller->session_user != NONE)
	{
		network_session_interface_clear_user(controller->session_user);
		controller->session_user = NONE;
	}
	player_slot_clear_profile(index);
	controller->session_user = NONE;
	*(dword *)controller = 0;
	memset(controller->xuid, 0, sizeof(controller->xuid));
	controller->unknown014 = NONE;
	controller->team = 0;
	controller->handicap = 0;
	controller->name[0] = 0;
}

// Saves the profile of every signed in slot that changed during the game.
// @retail 0x190e37
void player_slots_save_changed_profiles(void)
{
	long index;

	for (index = 0; index != NONE; index = player_slot_iterate_next(index))
	{
		s_controller *controller = controller_get(index);

		if ((*(dword *)controller & 0x10) && (*(dword *)controller & 0x40))
		{
			player_profile_store(controller->profile_index, &controller->profile);
		}
	}
}

// Starts saving the changed profiles of the signed in slots; value is the c_saved_game_request_group that the
// requests come from.
// @retail 0x190e71
void player_slots_start_saving_profiles(long value)
{
	long index;

	for (index = 0; index != NONE; index = player_slot_iterate_next(index))
	{
		s_controller *controller = controller_get(index);

		if ((*(dword *)controller & 0x10) && (*(dword *)controller & 0x40))
		{
			player_game_store_profile(index, controller->profile_index, (s_player_profile_settings *)&controller->profile, value);
		}
	}
}

/* a controller's gamepad preferences (0x1c bytes; input_gamepad_preferences.cpp) */
struct s_gamepad_preferences
{
	real look_sensitivity_horizontal;
	real look_sensitivity_vertical;
	char button_map[16];
	short stick_layout;
	bool is_look_inverted;
	bool is_flight_look_inverted;
};

void input_preferences_set_defaults(s_gamepad_preferences *preferences);

/* the input users' gamepad preferences (player_input_lifecycle.cpp) */
extern byte g_input_gamepad_globals[];

/* the look speeds for the sensitivity settings 1 to 10 */
const real g_player_slot_vertical_sensitivity_table[10] = { 40.0f, 50.0f, 60.0f, 70.0f, 80.0f, 90.0f, 100.0f, 110.0f, 120.0f, 130.0f };
const real g_player_slot_horizontal_sensitivity_table[10] = { 80.0f, 100.0f, 120.0f, 140.0f, 160.0f, 180.0f, 200.0f, 220.0f, 240.0f, 260.0f };

#define PIN(value, low, high) ((value) < (low) ? (low) : ((value) > (high) ? (high) : (value)))

/* sets the controller's gamepad preferences from the slot's profile. The button layouts 1 to 3 each change
   two buttons of the default map */
// @retail 0x190c34
void player_slot_apply_gamepad_settings(long index)
{
	s_controller_settings *settings = (s_controller_settings *)((byte *)controller_get(index) + 0x114);
	s_gamepad_preferences preferences;

	short vertical_index;
	short horizontal_index;

	input_preferences_set_defaults(&preferences);
	vertical_index = PIN(settings->sensitivity, 1, 10) - 1;
	horizontal_index = PIN(settings->sensitivity, 1, 10) - 1;
	preferences.look_sensitivity_vertical = g_player_slot_vertical_sensitivity_table[vertical_index];
	preferences.look_sensitivity_horizontal = g_player_slot_horizontal_sensitivity_table[horizontal_index];
	preferences.stick_layout = settings->look_mode > 3 ? 3 : settings->look_mode;
	switch (settings->invert)
	{
	case 1:
		preferences.button_map[6] = 7;
		preferences.button_map[7] = 6;
		break;
	case 2:
		preferences.button_map[4] = 6;
		preferences.button_map[6] = 1;
		break;
	case 3:
		preferences.button_map[4] = 15;
		preferences.button_map[11] = 1;
		break;
	}
	preferences.is_look_inverted = settings->invert_look;
	preferences.is_flight_look_inverted = settings->invert_flight_controls;
	((s_gamepad_preferences *)g_input_gamepad_globals)[index] = preferences;
}

// Gets the index of the window that belongs to a controller, or 4 for the one all share.
// @retail 0x1910b8
long controller_get_window_index(long controller)
{
	switch (controller)
	{
	case 0:
		return 0;
	case 1:
		return 1;
	case 2:
		return 2;
	case 3:
		return 3;
	}
	return 4;
}

// Gets the campaign level chosen last, from the first signed in slot or the global preferences, or 1 when
// neither has one.
// @retail 0x1910d9
long player_slots_get_campaign_level(void)
{
	long index;

	for (index = 0; index != NONE; index = player_slot_iterate_next(index))
	{
		if (TEST_FIELD_BIT(controller_get(index)->signed_in))
		{
			long result = player_slot_get_campaign_level(index);
			if (result != NONE)
			{
				return result;
			}
			break;
		}
	}
	if (global_preferences_globals.current.last_campaign_level == NONE)
	{
		return 1;
	}
	return global_preferences_globals.current.last_campaign_level;
}

// Notes that an unplugged controller must be plugged in again, if its slot is signed in or a window needs it.
// @retail 0x191234
void controller_flag_for_reconnect(long index)
{
	bool result = true;
	if (!TEST_FIELD_BIT(controller_get(index)->signed_in))
	{
		if (!window_manager_is_controller_required(index))
			result = false;
	}
	if (result)
		((s_player_slots_storage *)g_player_slots)->reconnect[index] = true;
	else
		((s_player_slots_storage *)g_player_slots)->reconnect[index] = false;
}

/* the choice callback of the reconnect dialog: false while a controller whose slot is signed in, or that a
   window needs (window_manager_is_controller_required), is unplugged; else a campaign goes on */
// @retail 0x191135
bool __stdcall controller_reconnect_dialog_accepted(long controller_index)
{
	bool result = true;
	long index;

	for (index = 0; index != NONE; index = controller_next(index))
	{
		if ((TEST_FIELD_BIT(controller_get(index)->signed_in) || window_manager_is_controller_required(index)) && !g_input_globals.gamepads[(short)index])
		{
			result = false;
			goto done;
		}
	}
	if (g_current_game_options->state == 1)
	{
		g_game_time_globals->is_paused = false;
	}
done:
	return result;
}

/* the closed callback of the reconnect dialog: while such a controller is still unplugged, the dialog changes
   to the message for it (the last one, when there are several). A campaign is paused again */
// @retail 0x19119c
bool __stdcall controller_reconnect_dialog_closed(c_ui_screen *screen, long dialog_id)
{
	long index;

	for (index = 0; index != NONE; index = controller_next(index))
	{
		// Written this way to match the original's code.
		s_controller const *controller = controller_get(index);
		if ((TEST_FIELD_BIT(((s_controller const volatile *)controller)->signed_in) || window_manager_is_controller_required(index)) && !g_input_globals.gamepads[(short)index])
		{
			((c_dialog_screen *)screen)->set_dialog(controller_dialog_id(index), false);
			screen->set_user_flags(1 << index);
		}
	}
	if (g_current_game_options->state == 1)
	{
		g_game_time_globals->is_paused = true;
	}
	return false;
}

char const *level_get_scenario_path(long campaign_id, long map_id);

bool window_manager_window_has_dialog(long channel, long index, long dialog_id);

/* tells whether the reconnect dialog of any controller is showing */
// @retail 0x18f973
bool controller_reconnect_dialog_is_shown(void)
{
	if (window_manager_window_has_dialog(0, 4, 0x1c)
		|| window_manager_window_has_dialog(0, 4, 0x1d)
		|| window_manager_window_has_dialog(0, 4, 0x1e)
		|| window_manager_window_has_dialog(0, 4, 0x1f))
	{
		return true;
	}
	return false;
}

/* the scenario's type at +0x10; 0 is a campaign level */
struct s_scenario_type_view
{
	byte unknown00[0x10];
	short type;
};

bool controller_reconnect_dialog_allowed(void);
long game_time_is_paused(void);
void sound_system_pause_or_resume(long value);

/* shows the reconnect dialog for the first unplugged controller that is needed, and pauses a campaign and its
   sound */
// @retail 0x18f9be
void controller_reconnect_dialog_update(void)
{
	dword index;

	for (index = 0; index < MAXIMUM_CONTROLLERS; index++)
	{
		if (((s_player_slots_storage *)g_player_slots)->reconnect[index])
		{
			if (!controller_reconnect_dialog_is_shown() && controller_reconnect_dialog_allowed())
			{
				short type;

				dialog_ok_show(0, controller_dialog_id(index), 4, 1 << index, controller_reconnect_dialog_accepted, controller_reconnect_dialog_closed);
				type = g_scenario ? ((s_scenario_type_view *)g_scenario)->type : NONE;
				if (type == 0 && !(byte)game_time_is_paused())
				{
					g_game_time_globals->is_paused = true;
					sound_system_pause_or_resume(0);
				}
			}
			return;
		}
	}
}

// Gets the scenario path of the campaign level chosen last, or an empty string.
// @retail 0x191117
char const *player_slots_campaign_level_path(void)
{
	long map_id = player_slots_get_campaign_level();

	if (map_id != NONE)
	{
		char const *path = level_get_scenario_path(1, map_id);

		if (path)
			return path;
	}

	return "";
}

struct s_long_pair;
s_long_pair *network_session_interface_get_data_4999(void);
bool voice_port_can_talk(long port);
bool session_party_can_add_player(void);

/* tells the online service what friends see of the slot's online user, when it changed: online, in a
   multiplayer game, joinable, with voice, and the session to join. A guest has no such state */
// @retail 0x190f9b
void player_slot_update_friends_status(long index)
{
	if (!player_slot_is_guest(index) && online_is_logged_on())
	{
		s_controller *controller = controller_get(index);
		XNKID const *session_id = (XNKID const *)network_session_interface_get_data_4999();
		dword flags = !controller->profile.appear_offline;

		if (!session_id)
		{
			if (controller->has_session)
			{
				memset(controller->session_id, 0, sizeof(controller->session_id));
				controller->has_session = false;
				controller->notification_dirty = true;
			}
		}
		else
		{
			if (!controller->has_session || memcmp(controller->session_id, session_id, sizeof(controller->session_id)) != 0)
			{
				controller->has_session = true;
				*(XNKID *)controller->session_id = *session_id;
				controller->notification_dirty = true;
			}
			if (controller->presence & 0xc0000000)
				flags |= XONLINE_FRIENDSTATE_FLAG_PLAYING;
			if (session_party_can_add_player())
				flags |= XONLINE_FRIENDSTATE_FLAG_JOINABLE;
		}
		if (voice_port_can_talk(index))
			flags |= XONLINE_FRIENDSTATE_FLAG_VOICE;
		if (controller->notification_flags != flags)
		{
			controller->notification_flags = flags;
			controller->notification_dirty = true;
		}
		if (controller->notification_dirty)
		{
			online_set_notification_state(controller->has_session ? (XNKID const *)controller->session_id : NULL, index, (BYTE *)&controller->presence, controller->notification_flags);
			controller->notification_dirty = false;
		}
	}
}