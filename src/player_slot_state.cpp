// @flags /O1 /Oi /arch:SSE /Gr
/* Each controller has a local player slot in g_player_slots. Its profile and online account determine
   what the network session and friends see. The profile also records campaign progress and gamepad settings.
   This file also handles profile sign-in and sign-out, voice permissions, online tasks and profile saves.
   Start at player_slot_get_session_record for what the session sees, player_slot_update_friends_status for what
   friends see, controllers_update_menu_input for menu events and controller_reconnect_dialog_update for missing
   controllers. */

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
#include "screen_widgets.h"
#include "player_slot_state.h"
#include "player_slots.h"
#include "online_tasks.h"
#include "session_local_users.h"
#include "unicode_characters.h"
#include "unicode_strings.h"
#include "player_configuration_checks.h"
#include "network_voice.h"
#include "ui_drawing_and_resources.h"
#include "saved_game_profile_writer.h"
#include "window_manager.h"
#include "online_teams_enumerate.h"
#include "saved_game_profile_references.h"
#include "transport_state.h"
#include "window_manager_events.h"
#include "profile_mode_screen.h"
#include "online_account_picker.h"
#include "online_logon.h"
#include "session_lobby_hosting.h"
#include "input_gamepad_preferences.h"
#include "level_catalog.h"
#include "controller_reconnect_dialog.h"
#include "game_time.h"
#include "sound_playback.h"
#include "session_lobby.h"
#include "gamepad_preferences.h"
#include "settings_menu_rows.h"
#include "layout_checks.h"
#include "network_session_records.h"
#include "game_loop.h"
#include "map_tags_and_load_progress.h"
#include "player_profile_storage.h"
#include "value_limits.h"

// This file also uses the storage that follows the four slots.
#undef g_player_slots

enum
{
	/* A stick counts as pushed for the menus from about 90 percent of the way on. */
	k_menu_stick_threshold = 0x7332,
	k_full_stick_deflection = 0x7fff,
	/* How long a stick or a directional pad button has to be held to act once more. */
	k_menu_repeat_milliseconds = 250,
	k_first_button_frame = 1,

	// Stick events use the first value beyond the button range.
	k_menu_event_value_stick = k_all_gamepad_buttons_count,

	k_look_sensitivity_setting_count = k_highest_look_sensitivity - k_lowest_look_sensitivity + 1,
	k_highest_session_team = 16
};

// The controller settings in the middle of a profile, from profile.controller_flags on. s_player_profile_settings in
// screen_widgets.h shows them within the whole profile. The rumble code reads vibration_disabled separately.
struct s_controller_settings
{
	dword invert_look : 1;
	dword vibration_disabled : 1;
	dword invert_flight_controls : 1;
	byte button_layout;
	byte thumbstick_layout;
	byte look_sensitivity;
	byte unknown007;
};
CHECK_OFFSET(s_controller_settings, button_layout, sizeof(dword));
CHECK_OFFSET(s_player_profile_settings, controller_flags, offsetof(s_player_profile, controller_flags));
CHECK_OFFSET(s_player_profile_settings, look_sensitivity, offsetof(s_player_profile, look_sensitivity));
CHECK_LAYOUT(offsetof(s_player_profile, controller_flags) + offsetof(s_controller_settings, button_layout) ==
	offsetof(s_player_profile_settings, button_layout));
CHECK_LAYOUT(offsetof(s_player_profile, controller_flags) + offsetof(s_controller_settings, thumbstick_layout) ==
	offsetof(s_player_profile_settings, thumbstick_layout));
CHECK_LAYOUT(offsetof(s_player_profile, controller_flags) + offsetof(s_controller_settings, look_sensitivity) ==
	offsetof(s_player_profile, look_sensitivity));

// Gives the slot of a controller from 0 to 3, including its profile and online account.
inline s_player_slot_view *controller_get(long index)
{
	return (s_player_slot_view *)&g_player_slots.slots[index];
}

// Goes on to the next controller, or gives NONE after the last one.
inline long controller_next(long index)
{
	long next = NONE;

	if (index >= 0 && index < k_player_slot_count - 1)
	{
		next = index + 1;
	}
	return next;
}

// Returns the ID of the dialog that asks the player to reconnect this controller.
__forceinline long controller_dialog_id(long index)
{
	long dialog_id;

	switch (index)
	{
	case 0:
		dialog_id = _dialog_reconnect_controller_1;
		break;
	case 1:
		dialog_id = _dialog_reconnect_controller_2;
		break;
	case 2:
		dialog_id = _dialog_reconnect_controller_3;
		break;
	default:
		dialog_id = _dialog_reconnect_controller_4;
		break;
	}
	return dialog_id;
}

// The Xbox Live user identifier (XUID) includes guest and voice flags in dwUserFlags.
// Guest zero is the account holder.
// logon_user_voice_allowed checks bit 16 for a voice restriction.
struct s_online_user_flags
{
	dword guest_number : 2;
	dword : 14;
	dword voice_not_allowed : 1;
};

// Returns the user ID or NULL for a missing user.
inline XUID const *online_user_get_xuid(XONLINE_USER const *user)
{
	XUID const *xuid = NULL;

	if (user)
	{
		xuid = &user->xuid;
	}
	return xuid;
}

// Returns the online name or an empty string for a missing user.
inline char const *online_user_get_gamertag(XONLINE_USER const *user)
{
	char const *gamertag = "";

	if (user)
	{
		gamertag = user->szGamertag;
	}
	return gamertag;
}

// Which way a stick or the directional pad points. Each axis runs from -0x8000 to 0x7fff, right and up positive.
struct s_menu_direction
{
	short x;
	short y;
};
CHECK_SIZE(s_menu_direction, sizeof(dword));

// What each controller last did in the menus, to tell a new push from a held one and to time the repeats.
struct s_controller_input_globals
{
	s_menu_direction last_direction[k_player_slot_count];
	dword last_time[k_player_slot_count];  /* Milliseconds at the last direction event, or 0 after a return to neutral. */
	bool active[k_player_slot_count];  /* The last direction sent to controller_send_direction_event was nonzero. */
};

s_controller_input_globals g_controller_menu_directions;

void online_get_logon_users(XONLINE_USER *users);

/* Gets the slot's XUID and builds its player properties for the network session. Either output may be NULL.
   The xuid buffer receives a full XUID. The slot fills in a copy of the session's current properties or defaults.
   The requested team stays NONE or is clamped to the session range. The party host applies its own team limit. */
// @retail 0x18fd94
void player_slot_get_session_record(long index, dword *xuid, s_player_properties *record)
{
	s_player_slot_view *controller = controller_get(index);
	bool has_session_user = controller->session_user_index >= 0 &&
		controller->session_user_index < k_player_slot_count;

	if (xuid)
	{
		memcpy(xuid, &controller->xuid, sizeof(controller->xuid));
	}
	if (record)
	{
		long controller_index;
		long voice_flags;
		long team;

		// A successful lookup preserves the matchmaking fields that the slot does not supply.
		player_configuration_reset(record);
		if (!has_session_user || !network_session_interface_get_user_properties(controller->session_user_index,
			&controller_index, (byte *)record, &voice_flags))
		{
			player_configuration_reset(record);
		}

		// Use the slot's current display name and the profile's appearance.
		unicode_string_copy(record->name, controller->name, k_session_player_name_length);
		memcpy(record->appearance, controller->profile.appearance_words, sizeof(record->appearance));
		if (controller->clan.xuid.qwUserID != 0)
		{
			*(XUID *)record->clan_id = controller->clan.xuid;
			memcpy(record->group_title, controller->clan.name, sizeof(record->group_title));
		}
		else
		{
			memset(record->clan_id, 0, sizeof(record->clan_id));
			memset(record->group_title, 0, sizeof(record->group_title));
		}
		record->handicap = (char)controller->handicap;
		record->has_reached_betrayal_limit = controller->betrayal_limit_reached;
		record->access_level = (char)controller->bungienet_user_level;
		team = controller->team;
		if (team == NONE)
		{
			record->team = (char)team;
		}
		else
		{
			if (team < 0)
				team = 0;
			else if (team > k_highest_session_team)
				team = k_highest_session_team;
			record->team = (char)team;
		}
	}
}

/* Sends the slot's record and voice flags only if it has a session user. */
// @retail 0x18fe9e
void player_slot_send_session_record(long index)
{
	s_player_slot_view *controller = controller_get(index);

	if (controller->session_user_index != NONE)
	{
		s_player_properties record;
		dword xuid[sizeof(XUID) / sizeof(dword)];

		player_slot_get_session_record(index, xuid, &record);
		network_session_interface_set_user_properties(controller->session_user_index, index, (byte *)&record,
			voice_get_controller_voice_state(index));
	}
}

void __stdcall player_slot_change_profile(long controller, s_player_profile *profile, long profile_index);

/* Takes the profile out of the slot: clears it, releases its file index and clears the signed-in flag.
   The session user stays. */
// @retail 0x18fc08
void player_slot_clear_profile(long index)
{
	s_player_slot_view *controller = controller_get(index);

	if (controller->signed_in)
	{
		if (controller->profile_index != NONE)
			saved_game_forget_profile_index(controller->profile_index);
		memset(&controller->profile, 0, sizeof(controller->profile));
		controller->signed_in = false;
		controller->profile_index = NONE;
	}
}

/* Updates the slot's display name and stores the record in the local session interface if the slot has a session user.
   Online slots use the gamertag, numbered for guests. Other slots use the signed-in profile's name
   or an empty string. */
// @retail 0x190eb3
void player_slot_update_name(long index)
{
	s_player_slot_view *controller = controller_get(index);

	if (TEST_FIELD_BIT(controller_get(index)->live))
	{
		XONLINE_USER *user = &controller->user;
		XUID const *xuid = online_user_get_xuid(user);

		if (xuid->dwUserFlags & k_user_guest_number_mask)
		{
			long guest_number = (char)online_user_get_xuid(user)->dwUserFlags & (long)k_user_guest_number_mask;
			word guest_format[k_ui_text_capacity];

			guest_format[0] = 0;
			ui_definition_get_string(_text_guest_of_account, guest_format);
			unicode_string_snprintf(controller->name, k_session_player_name_length, guest_format, (short)guest_number,
				online_user_get_gamertag(user));
		}
		else
		{
			unicode_string_snprintf(controller->name, k_session_player_name_length, (const word *)L"%hs",
				online_user_get_gamertag(user));
		}
	}
	else if (TEST_FIELD_BIT(controller_get(index)->signed_in))
	{
		unicode_string_copy(controller->name, controller->profile.name_words, k_session_player_name_length);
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
	s_player_slot_view *controller = controller_get(index);

	if (active)
		controller->live = true;
	else
		controller->live = false;
	if (!active)
		player_slot_update_name(index);
}

/* Copies the online user and refreshes the display name using the slot's current online flag.
   Allocates a session user if needed before assigning the online ID. */
// @retail 0x18fee9
void player_slot_set_online_user(XONLINE_USER const *user, long index)
{
	s_player_slot_view *controller = controller_get(index);

	controller->user = *user;
	player_slot_update_name(index);
	if (controller->session_user_index == NONE)
	{
		controller->session_user_index = network_session_interface_allocate_user((dword *)&controller->xuid);
	}
	memcpy(&controller->xuid, online_user_get_xuid(&controller->user), sizeof(controller->xuid));
	network_session_interface_set_user_xuid(controller->session_user_index, &controller->xuid);
}

// Stores the gamertag in the profile for a signed-in, non-default profile with a file index.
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
			strncpy(profile.gamertag, name, (long)sizeof(profile.gamertag));
			profile.gamertag[(long)sizeof(profile.gamertag) - 1] = 0;
			player_slot_change_profile(index, &profile, profile_index);
		}
	}
}

// Tells whether the slot's stored online user is a guest of another account.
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
		if (TEST_FIELD_BIT(controller_get(index)->live) && !player_slot_is_guest(index))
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
				s_player_slot_view *other = controller_get(index);

				if (TEST_FIELD_BIT(controller_get(index)->live))
				{
					XUID const *own_xuid = online_user_get_xuid(&controller_get(controller)->user);
					XUID const *other_xuid = online_user_get_xuid(&other->user);

					if (own_xuid && other_xuid && own_xuid->qwUserID == other_xuid->qwUserID)
					{
						count++;
					}
				}
			}
		}
	}
	return count;
}

// Signs out every other online slot with the account holder's user ID.
// Does nothing if the controller belongs to a guest.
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
				s_player_slot_view *other = controller_get(index);

				if (TEST_FIELD_BIT(controller_get(index)->live))
				{
					XUID const *own_xuid = online_user_get_xuid(&controller_get(controller)->user);
					XUID const *other_xuid = online_user_get_xuid(&other->user);

					if (own_xuid && other_xuid && own_xuid->qwUserID == other_xuid->qwUserID)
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
		if (TEST_FIELD_BIT(controller_get(index)->live))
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
		if (TEST_FIELD_BIT(controller_get(index)->live))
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
void player_slot_set_last_playlist(long index, long playlist_index)
{
	if (TEST_FIELD_BIT(controller_get(index)->signed_in))
	{
		s_player_profile profile;
		long profile_index;

		player_slot_get_profile(index, &profile, &profile_index);
		profile.last_playlist_index = playlist_index;
		player_slot_change_profile(index, &profile, profile_index);
	}
}

// Builds the presence update for friends and marks it for sending if it changed.
// @retail 0x19034d
void player_slot_set_presence(long index, long state, long multiplayer_mode, long lobby_privacy, short state_minutes,
	short session_minutes)
{
	s_player_slot_view *controller = controller_get(index);

	if (TEST_FIELD_BIT(controller_get(index)->live))
	{
		s_online_presence_source source;
		s_online_presence presence;
		// Compare the four bytes friends receive. Several minute counts can have the same encoding.
		s_online_presence *packed_presence = &presence;

		memset(&source, 0, sizeof(source));
		source.state = state;
		source.state_minutes = state_minutes;
		source.session_minutes = session_minutes;
		source.multiplayer_mode = multiplayer_mode;
		source.lobby_privacy = lobby_privacy;
		online_presence_build(packed_presence, &source);
		if (memcmp(&controller->presence, packed_presence, sizeof(controller->presence)) != 0)
		{
			controller->presence = *packed_presence;
			controller->friends_status_changed = true;
		}
	}
}

// Remembers the campaign level chosen last in the slot's profile.
// @retail 0x1903c2
void player_slot_set_campaign_level(long index, long map_id)
{
	if (map_id != NONE)
	{
		s_player_profile profile;
		long profile_index;

		player_slot_get_profile(index, &profile, &profile_index);
		if (profile_index != NONE && profile.last_campaign_level != map_id)
		{
			profile.last_campaign_level = map_id;
			player_slot_change_profile(index, &profile, profile_index);
		}
	}
}

// Remembers the campaign level chosen last, in each profile that has a file index and in the global preferences.
// Only the preferences store NONE.
// @retail 0x19040d
void player_slots_set_campaign_level(long map_id)
{
	long index;

	for (index = 0; index != NONE; index = controller_next(index))
	{
		player_slot_set_campaign_level(index, map_id);
	}
	global_preferences_globals.current.last_campaign_level = map_id;
	global_preferences_globals.dirty = true;
}

/* Notes the campaign level that the player reached on a difficulty, if it is the furthest one yet and the profile has a
   file index. */
// @retail 0x19043f
void player_slot_raise_level_reached(long index, long difficulty, long map_id)
{
	if (map_id != NONE)
	{
		s_player_profile profile;
		long profile_index;

		player_slot_get_profile(index, &profile, &profile_index);
		if (profile_index != NONE && profile.furthest_levels[difficulty] < map_id)
		{
			profile.furthest_levels[difficulty] = map_id;
			player_slot_change_profile(index, &profile, profile_index);
		}
	}
}

// Sets the saved campaign flag if the profile has a file index.
// The caller can set it before the campaign save finishes.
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

// Returns true if the profile has a file index and its saved campaign flag is set.
// The flag can be set before the save finishes.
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

// Returns the last campaign level, or the default one if the slot has no profile file index.
// @retail 0x1904ff
long player_slot_get_campaign_level(long index)
{
	s_player_profile profile;
	long profile_index;
	long result = k_default_campaign_level;

	player_slot_get_profile(index, &profile, &profile_index);
	if (profile_index != NONE)
	{
		result = profile.last_campaign_level;
	}
	return result;
}

void player_profile_get_furthest_level(s_player_profile *profile, long *best_map_id, long *best_difficulty);

/* Writes the furthest known campaign level to best_map_id and its difficulty to best_difficulty.
   Without a profile index or a recognized level, writes NONE and the normal difficulty. */
// @retail 0x19052c
void player_slot_get_furthest_level(long index, long *best_map_id, long *best_difficulty)
{
	s_player_profile profile;
	long profile_index;

	player_slot_get_profile(index, &profile, &profile_index);
	if (profile_index != NONE)
	{
		player_profile_get_furthest_level(&profile, best_map_id, best_difficulty);
	}
	else
	{
		*best_map_id = NONE;
		*best_difficulty = _game_difficulty_normal;
	}
}

/* Returns the furthest campaign level among signed-in profiles with file indices, or NONE. */
// @retail 0x190565
long player_slots_get_furthest_level(void)
{
	long furthest_map_id = NONE;
	long index;

	for (index = 0; index != NONE; index = controller_next(index))
	{
		if (TEST_FIELD_BIT(controller_get(index)->signed_in))
		{
			long map_id;
			long difficulty;

			player_slot_get_furthest_level(index, &map_id, &difficulty);
			if (map_id > furthest_map_id)
			{
				furthest_map_id = map_id;
			}
		}
	}
	return furthest_map_id;
}

// Opens the screen where the player chooses a profile. If the window manager requires online play
// and the network is down, it shows a warning instead. The online argument selects the sign-in mode.
// In online mode, choosing a profile starts online sign-in if the network is running.
// @retail 0x1905bf
void player_slot_open_profile_screen(long controller, bool online)
{
	if (g_window_manager.requires_online_play && !transport_is_started())
	{
		dialog_ok_show(_window_channel_dialog, _dialog_online_play_needs_network, k_window_channel_shared_window,
			player_slots_signed_in_mask(), 0, 0);
	}
	else
	{
		window_manager_open_submenu_screen(1 << controller,
			(long)(online ? profile_mode_screen_load_online : profile_mode_screen_load));
	}
}

/* Starts sign-in with the chosen profile. The first load supplies the name for global preferences.
   set_profile_index loads the profile again for sign-in. The account picker opens if the console
   is already logged on or if the network is running and no slot is signed in. Otherwise the slot
   tries to sign in locally. Local sign-in requires the second load to succeed and a file index. */
// @retail 0x19060a
void player_slot_sign_in_profile(long controller, long profile_index)
{
	bool select_account;
	s_player_profile_settings settings;
	s_player_slot_profile *slot;

	if (online_is_logged_on() || (transport_is_started() && !player_slot_count_active()))
		select_account = true;
	else
		select_account = false;
	slot = player_slot_profile_get(controller);
	// As in the original, a failed read leaves the name passed to preferences uninitialized.
	player_profile_load(profile_index, &settings);
	slot->initialize(controller);
	slot->set_profile_index(profile_index);
	global_preferences_set_profile_name(controller, (wchar_t const *)settings.name);
	if (select_account)
	{
		s_screen_parameters parameters;

		parameters.unused0c = 0;
		screen_parameters_initialize((s_screen_parameters *)&parameters,
			(long)(k_screen_skips_history_flag | k_screen_clears_history_flag), 0, 1 << controller,
			_window_channel_submenu, k_window_channel_shared_window, (long)online_open_account_picker);
		parameters.load(&parameters);
	}
	else
	{
		slot->sign_in(NULL);
	}
}

/* Returns true if the controller's logged-on user has a nonzero user ID, is not a guest
   and has no voice restriction. */
__forceinline bool logon_user_voice_allowed(long index)
{
	XONLINE_USER users[XONLINE_MAX_LOGON_USERS];
	XONLINE_USER *user;

	online_get_logon_users(users);
	user = &users[index];
	if (user && (user->xuid.qwUserID != 0) && !XOnlineIsUserGuest(user->xuid.dwUserFlags) &&
		!TEST_FIELD_BIT(((s_online_user_flags *)&user->xuid.dwUserFlags)->voice_not_allowed))
	{
		return true;
	}
	return false;
}

/* Ends the logon, signs every slot out and leaves both network sessions. */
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

// Tells whether the slot's player may use voice. System link always allows it. Online voice requires a non-guest
// user ID with no voice restriction.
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

// Looks up the slot's clan again. Cancels both lookups that are under way and clears the clan record. Only online
// account holders start a new lookup, whose results player_slots_update collects.
// @retail 0x190728
void player_slot_refresh_clan(long index)
{
	s_player_slot_view *controller = controller_get(index);

	if (controller->clan_task != NONE)
	{
		online_task_close(controller->clan_task);
		controller->clan_task = NONE;
	}
	if (controller->clan_member_task != NONE)
	{
		online_task_close(controller->clan_member_task);
		controller->clan_member_task = NONE;
	}
	memset(&controller->clan, 0, sizeof(controller->clan));
	memset(&controller->clan_roster_entry, 0, sizeof(controller->clan_roster_entry));
	if (TEST_FIELD_BIT(controller_get(index)->live) && !player_slot_is_guest(index))
	{
		controller->clan_task = online_teams_enumerate(index, online_user_get_xuid(&controller->user));
	}
}

// Returns true on the first frame of a press or after the button has been held for 250 milliseconds.
// Only the directional pad uses this test. controller_send_direction_event times subsequent repeats.
// The separate declaration enables inlining in the menu input loop.
inline bool controller_button_is_repeating(byte frames_down, word msec_down);

// Tells whether a button was pressed in this frame or has been held long enough to act again.
// @retail 0x1907bf
bool controller_button_is_repeating(byte frames_down, word msec_down)
{
	bool result = false;

	if (frames_down == k_first_button_frame || msec_down >= k_menu_repeat_milliseconds)
	{
		result = true;
	}
	return result;
}

// Returns the distance from center on one axis. The full negative range fits in a long after negation.
PRIVATE __forceinline long controller_direction_magnitude(short axis)
{
	return axis >= 0 ? axis : -axis;
}

// Returns 1 for right or up, -1 for left or down and 0 at center.
PRIVATE __forceinline long controller_direction_sign(short axis)
{
	if (axis == 0)
		return 0;
	return axis >= 0 ? 1 : -1;
}

// Tells the menus that the player pushes in a direction. An axis that has just reached k_menu_stick_threshold
// sends an event at once, and one that is held sends another after each k_menu_repeat_milliseconds. Horizontal
// input wins diagonals. The event identifies the pad button or the stick.
// @retail 0x190a3d
void controller_send_direction_event(long controller, s_menu_direction const *direction, dword time, long direction_source)
{
	if (direction->x == 0 && direction->y == 0)
	{
		g_controller_menu_directions.last_time[controller] = 0;
	}
	else
	{
		short horizontal = direction->x;

		if ((controller_direction_magnitude(horizontal) >= k_menu_stick_threshold &&
				controller_direction_magnitude(g_controller_menu_directions.last_direction[controller].x) <
					k_menu_stick_threshold) ||
			(controller_direction_magnitude(direction->y) >= k_menu_stick_threshold &&
				controller_direction_magnitude(g_controller_menu_directions.last_direction[controller].y) <
					k_menu_stick_threshold) ||
			time - g_controller_menu_directions.last_time[controller] >= k_menu_repeat_milliseconds)
		{
			s_controller_event event;

			event.controller_index = controller;
			event.param = direction_source;
			event.amount = NONE;
			if (controller_direction_magnitude(horizontal) >= k_menu_stick_threshold)
			{
				event.type = controller_direction_sign(horizontal) > 0 ?
					(long)_widget_event_right : (long)_widget_event_left;
			}
			else
			{
				short vertical = direction->y;
				if (controller_direction_magnitude(vertical) < k_menu_stick_threshold)
				{
					goto done;
				}
				event.type = controller_direction_sign(vertical) <= 0 ?
					(long)_widget_event_down : (long)_widget_event_up;
			}
			window_manager_dispatch_controller_event(&event);
			g_controller_menu_directions.last_time[controller] = time;
		}
	}
done:
	// The menu remembers both axes even when the repeat timer blocks the event.
	g_controller_menu_directions.last_direction[controller] = *direction;
}

// Sends a button press to the menus with the gamepad button number.
// controller_send_direction_event handles the four pad directions.
// The switch is written this way to match the original's code.
// @retail 0x190b65
void controller_send_button_event(long controller, byte button)
{
	s_controller_event event;

	event.type = _widget_event_button;
	event.controller_index = controller;
	switch (button)
	{
	case _gamepad_button_a:
		event.param = _gamepad_button_a;
		break;
	case _gamepad_button_b:
		event.param = _gamepad_button_b;
		break;
	case _gamepad_button_x:
		event.param = _gamepad_button_x;
		break;
	case _gamepad_button_y:
		event.param = _gamepad_button_y;
		break;
	case _gamepad_button_black:
		event.param = _gamepad_button_black;
		break;
	case _gamepad_button_white:
		event.param = _gamepad_button_white;
		break;
	case _gamepad_button_left_trigger:
		event.param = _gamepad_button_left_trigger;
		break;
	case _gamepad_button_right_trigger:
		event.param = _gamepad_button_right_trigger;
		break;
	case _gamepad_button_start:
		event.param = _gamepad_button_start;
		break;
	case _gamepad_button_back:
		event.param = _gamepad_button_back;
		break;
	case _gamepad_button_left_stick:
		event.param = _gamepad_button_left_stick;
		break;
	case _gamepad_button_right_stick:
		event.param = _gamepad_button_right_stick;
		break;
	default:
		__assume(0);
	}
	event.amount = k_menu_event_button_amount;
	window_manager_dispatch_controller_event(&event);
}

// The digital frame and hold-time arrays start with the pad, after the analog buttons.
#define DIGITAL_BUTTON(button) ((long)(button) - (long)k_gamepad_analog_button_count)

// Sends button presses and directions from connected controllers to the menus.
// The first new button press outside the directional pad ends the scan.
// Earlier controllers may already have sent directions. Directions do not end the scan.
// The stick takes priority over the directional pad.
// @retail 0x1907d6
void controllers_update_menu_input(dword time)
{
	long controller;

	for (controller = 0; controller != NONE; controller = controller_next(controller))
	{
		s_input_controller_sample const *state;

		// Only connected controllers with a current sample can move the menu.
		if (!g_input_globals.gamepads[(short)controller])
		{
			continue;
		}
		state = input_current_buttons_and_sticks(controller);
		if (!state)
		{
			continue;
		}

		long direction_source = k_menu_event_value_stick;
		s_menu_direction direction = { 0 };

		// The first new press in menu priority order wins.
		if (state->analog_button_frames_down[_gamepad_button_a] == k_first_button_frame)
		{
			controller_send_button_event(controller, _gamepad_button_a);
			return;
		}
		if (state->analog_button_frames_down[_gamepad_button_b] == k_first_button_frame)
		{
			controller_send_button_event(controller, _gamepad_button_b);
			return;
		}
		if (state->analog_button_frames_down[_gamepad_button_x] == k_first_button_frame)
		{
			controller_send_button_event(controller, _gamepad_button_x);
			return;
		}
		if (state->analog_button_frames_down[_gamepad_button_y] == k_first_button_frame)
		{
			controller_send_button_event(controller, _gamepad_button_y);
			return;
		}
		if (state->analog_button_frames_down[_gamepad_button_black] == k_first_button_frame)
		{
			controller_send_button_event(controller, _gamepad_button_black);
			return;
		}
		if (state->analog_button_frames_down[_gamepad_button_white] == k_first_button_frame)
		{
			controller_send_button_event(controller, _gamepad_button_white);
			return;
		}
		if (state->button_frames_down[DIGITAL_BUTTON(_gamepad_button_start)] == k_first_button_frame)
		{
			controller_send_button_event(controller, _gamepad_button_start);
			return;
		}
		if (state->button_frames_down[DIGITAL_BUTTON(_gamepad_button_back)] == k_first_button_frame)
		{
			controller_send_button_event(controller, _gamepad_button_back);
			return;
		}
		if (state->analog_button_frames_down[_gamepad_button_left_trigger] == k_first_button_frame)
		{
			controller_send_button_event(controller, _gamepad_button_left_trigger);
			return;
		}
		if (state->analog_button_frames_down[_gamepad_button_right_trigger] == k_first_button_frame)
		{
			controller_send_button_event(controller, _gamepad_button_right_trigger);
			return;
		}
		if (state->button_frames_down[DIGITAL_BUTTON(_gamepad_button_left_stick)] == k_first_button_frame)
		{
			controller_send_button_event(controller, _gamepad_button_left_stick);
			return;
		}
		if (state->button_frames_down[DIGITAL_BUTTON(_gamepad_button_right_stick)] == k_first_button_frame)
		{
			controller_send_button_event(controller, _gamepad_button_right_stick);
			return;
		}

		// Each stick axis counts only once it reaches the menu threshold.
		if (state->thumbsticks[_thumbstick_left_x] != 0 || state->thumbsticks[_thumbstick_left_y] != 0)
		{
			short horizontal = state->thumbsticks[_thumbstick_left_x];
			direction.x = controller_direction_magnitude(horizontal) >= k_menu_stick_threshold ? horizontal : 0;
			short vertical = state->thumbsticks[_thumbstick_left_y];
			direction.y = controller_direction_magnitude(vertical) >= k_menu_stick_threshold ? vertical : 0;
		}

		// The pad takes over when neither stick axis reaches the threshold.
		if (direction.x == 0 && direction.y == 0)
		{
			bool pad_direction_due = true;

			if (controller_button_is_repeating(state->button_frames_down[DIGITAL_BUTTON(_gamepad_button_pad_right)],
				state->button_msec_down[DIGITAL_BUTTON(_gamepad_button_pad_right)]))
			{
				direction.x = 1;
				direction.y = 0;
				direction_source = _gamepad_button_pad_right;
			}
			else if (controller_button_is_repeating(state->button_frames_down[DIGITAL_BUTTON(_gamepad_button_pad_left)],
				state->button_msec_down[DIGITAL_BUTTON(_gamepad_button_pad_left)]))
			{
				direction.x = -1;
				direction.y = 0;
				direction_source = _gamepad_button_pad_left;
			}
			else if (controller_button_is_repeating(state->button_frames_down[DIGITAL_BUTTON(_gamepad_button_pad_up)],
				state->button_msec_down[DIGITAL_BUTTON(_gamepad_button_pad_up)]))
			{
				direction.y = 1;
				direction_source = _gamepad_button_pad_up;
				direction.x = 0;
			}
			else if (controller_button_is_repeating(state->button_frames_down[DIGITAL_BUTTON(_gamepad_button_pad_down)],
				state->button_msec_down[DIGITAL_BUTTON(_gamepad_button_pad_down)]))
			{
				direction.y = -1;
				direction_source = _gamepad_button_pad_down;
				direction.x = 0;
			}
			else
			{
				pad_direction_due = false;
			}

			// A pad press acts like a fully deflected stick.
			if (pad_direction_due)
			{
				direction.x *= (long)k_full_stick_deflection;
				direction.y *= (long)k_full_stick_deflection;
			}
		}

		// Returning to neutral resets the repeat timer once.
		if (direction.x != 0 || direction.y != 0)
		{
			controller_send_direction_event(controller, &direction, time, direction_source);
			g_controller_menu_directions.active[controller] = true;
		}
		else if (g_controller_menu_directions.active[controller])
		{
			controller_send_direction_event(controller, &direction, time, direction_source);
			g_controller_menu_directions.active[controller] = false;
		}
	}
}

// Closes the online tasks that look up the slot's clan and its members.
// @retail 0x190d0a
void player_slot_dispose_online_tasks(long index)
{
	s_player_slot_view *controller = controller_get(index);

	if (controller)
	{
		if (controller->clan_task != NONE)
		{
			online_task_close(controller->clan_task);
			controller->clan_task = NONE;
		}
		if (controller->clan_member_task != NONE)
		{
			online_task_close(controller->clan_member_task);
			controller->clan_member_task = NONE;
		}
	}
}

// Clears the slot's online user, clan and presence, and goes back to the profile's name.
// @retail 0x190da5
void player_slot_clear_online_user(long index)
{
	s_player_slot_view *controller = controller_get(index);

	controller->live = false;
	controller->bungienet_user_level = 0;
	controller->betrayal_limit_reached = false;
	controller->has_new_messages = false;
	memset(&controller->user, 0, sizeof(controller->user));
	memset(&controller->clan, 0, sizeof(controller->clan));
	memset(&controller->clan_roster_entry, 0, sizeof(controller->clan_roster_entry));
	player_slot_dispose_online_tasks(index);
	controller->friends_status_changed = false;
	memset(&controller->presence, 0, sizeof(controller->presence));
	controller->has_session = false;
	memset(controller->session_id, 0, sizeof(controller->session_id));
	memcpy(controller->name, controller->profile.name_words, sizeof(controller->name));
}

// Signs the slot out. Clears the online user and local session user before releasing the profile and clearing the name.
// Sign-out also resets unknown14 to NONE. The game never reads this field.
// @retail 0x190d4b
void player_slot_sign_out(long index)
{
	s_player_slot_view *controller = controller_get(index);

	player_slot_clear_online_user(index);
	if (controller->session_user_index != NONE)
	{
		network_session_interface_clear_user(controller->session_user_index);
		controller->session_user_index = NONE;
	}
	player_slot_clear_profile(index);
	controller->session_user_index = NONE;
	controller->flags = 0;
	memset(&controller->xuid, 0, sizeof(controller->xuid));
	controller->unknown14 = NONE;
	controller->team = 0;
	controller->handicap = 0;
	controller->name[0] = 0;
}

// Saves changed profiles of signed-in slots with file indices. The unsaved flags stay set.
// @retail 0x190e37
void player_slots_save_changed_profiles(void)
{
	long index;

	for (index = 0; index != NONE; index = player_slot_iterate_next(index))
	{
		s_player_slot_view *controller = controller_get(index);

		if ((controller->flags & _player_slot_flag_signed_in) &&
			(controller->flags & _player_slot_flag_profile_unsaved))
		{
			player_profile_store(controller->profile_index, &controller->profile);
		}
	}
}

// Starts saves for changed profiles in signed-in slots. The requests go into the c_saved_game_request_group at
// the address, or stand alone if it is zero. The unsaved flags stay set.
// @retail 0x190e71
void player_slots_start_saving_profiles(long request_group)
{
	long index;

	for (index = 0; index != NONE; index = player_slot_iterate_next(index))
	{
		s_player_slot_view *controller = controller_get(index);

		if ((controller->flags & _player_slot_flag_signed_in) &&
			(controller->flags & _player_slot_flag_profile_unsaved))
		{
			// The save request takes the menu view of the same profile bytes.
			player_game_store_profile(index, controller->profile_index,
				(s_player_profile_settings *)&controller->profile, request_group);
		}
	}
}

// Each sensitivity selects a pair of look speeds in degrees per second.
const real g_player_slot_vertical_sensitivity_table[k_look_sensitivity_setting_count] =
{
	40.0f, 50.0f, 60.0f, 70.0f, 80.0f, 90.0f, 100.0f, 110.0f, 120.0f, 130.0f
};
const real g_player_slot_horizontal_sensitivity_table[k_look_sensitivity_setting_count] =
{
	80.0f, 100.0f, 120.0f, 140.0f, 160.0f, 180.0f, 200.0f, 220.0f, 240.0f, 260.0f
};

/* Sets up the gamepad as the profile wants it. A button layout other than the default changes two entries of the
   default map. */
// @retail 0x190c34
void player_slot_apply_gamepad_settings(long index)
{
	// The pointer goes straight to the controller settings to match the original's code.
	s_controller_settings *settings = (s_controller_settings *)&controller_get(index)->profile.controller_flags;
	s_gamepad_preferences preferences;

	short vertical_index;
	short horizontal_index;

	input_preferences_set_defaults(&preferences);
	// Both tables start at sensitivity one. Each index is calculated separately to match the original's code.
	vertical_index = PIN(settings->look_sensitivity, (long)k_lowest_look_sensitivity, (long)k_highest_look_sensitivity) -
		(long)k_lowest_look_sensitivity;
	horizontal_index = PIN(settings->look_sensitivity, (long)k_lowest_look_sensitivity, (long)k_highest_look_sensitivity) -
		(long)k_lowest_look_sensitivity;
	preferences.look_sensitivity_vertical = g_player_slot_vertical_sensitivity_table[vertical_index];
	preferences.look_sensitivity_horizontal = g_player_slot_horizontal_sensitivity_table[horizontal_index];
	preferences.stick_layout = settings->thumbstick_layout > _stick_layout_look_sideways_on_right ?
		(long)_stick_layout_look_sideways_on_right : settings->thumbstick_layout;
	switch (settings->button_layout)
	{
	case _button_layout_swapped_triggers:
		preferences.button_map[_gamepad_action_throw_grenade] = _gamepad_button_right_trigger;
		preferences.button_map[_gamepad_action_fire] = _gamepad_button_left_trigger;
		break;
	case _button_layout_melee_on_left_trigger:
		preferences.button_map[_gamepad_action_melee] = _gamepad_button_left_trigger;
		preferences.button_map[_gamepad_action_throw_grenade] = _gamepad_button_b;
		break;
	case _button_layout_melee_on_right_stick:
		preferences.button_map[_gamepad_action_melee] = _gamepad_button_right_stick;
		preferences.button_map[_gamepad_action_zoom] = _gamepad_button_b;
		break;
	}
	preferences.is_look_inverted = settings->invert_look;
	preferences.is_flight_look_inverted = settings->invert_flight_controls;
	// The input system stores the four controllers' preferences in one byte array.
	((s_player_gamepad_storage *)g_input_gamepad_globals)->preferences[index] = preferences;
}

// Gets the index of the window that belongs to a controller, or of the one all share.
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
	return k_window_channel_shared_window;
}

// Gets the campaign level chosen last, or the default level if none is remembered.
// The first signed-in slot supplies the default if it has no profile file index.
// The global preference applies if no slot is signed in or the first slot's saved level is NONE.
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
		return k_default_campaign_level;
	}
	return global_preferences_globals.current.last_campaign_level;
}

// Notes that an unplugged controller must be plugged in again, if its slot is signed in or a window needs it.
// @retail 0x191234
void controller_flag_for_reconnect(long index)
{
	bool required = true;
	if (!TEST_FIELD_BIT(controller_get(index)->signed_in))
	{
		if (!window_manager_is_controller_required(index))
			required = false;
	}
	if (required)
		g_player_slots.reconnect[index] = true;
	else
		g_player_slots.reconnect[index] = false;
}

/* Returns true to close the dialog on confirmation if every controller that a signed-in slot or
   a window needs is connected. Otherwise returns false. On success, clears the campaign pause
   until the next dialog update. */
// @retail 0x191135
bool __stdcall controller_reconnect_dialog_accepted(long controller_index)
{
	bool result = true;
	long index;

	for (index = 0; index != NONE; index = controller_next(index))
	{
		if ((TEST_FIELD_BIT(controller_get(index)->signed_in) || window_manager_is_controller_required(index)) &&
			!g_input_globals.gamepads[(short)index])
		{
			result = false;
			goto done;
		}
	}
	if (g_current_game->game_type == _game_state_campaign)
	{
		g_game_time_globals->is_paused = false;
	}
done:
	return result;
}

/* Updates the reconnect dialog and always returns false so the update never requests a close.
   The dialog shows the last missing controller that a signed-in slot or a window needs.
   The update also runs while the dialog closes. It pauses campaign play again even if no
   controller is missing. */
// @retail 0x19119c
bool __stdcall controller_reconnect_dialog_on_update(c_ui_screen *screen, long dialog_id)
{
	long index;

	for (index = 0; index != NONE; index = controller_next(index))
	{
		// Only the original compiler needs the cast to volatile.
		s_player_slot_view const *controller = controller_get(index);
		if ((TEST_FIELD_BIT(((s_player_slot_view const volatile *)controller)->signed_in) ||
			window_manager_is_controller_required(index)) && !g_input_globals.gamepads[(short)index])
		{
			((c_dialog_screen *)screen)->set_dialog(controller_dialog_id(index), false);
			screen->set_user_flags(1 << index);
		}
	}
	if (g_current_game->game_type == _game_state_campaign)
	{
		g_game_time_globals->is_paused = true;
	}
	return false;
}

/* Returns true if a reconnect dialog is open or pending for any of the four controllers. */
// @retail 0x18f973
bool controller_reconnect_dialog_is_shown(void)
{
	if (window_manager_window_has_dialog(_window_channel_priority_dialog, k_window_channel_shared_window,
			_dialog_reconnect_controller_1)
		|| window_manager_window_has_dialog(_window_channel_priority_dialog, k_window_channel_shared_window,
			_dialog_reconnect_controller_2)
		|| window_manager_window_has_dialog(_window_channel_priority_dialog, k_window_channel_shared_window,
			_dialog_reconnect_controller_3)
		|| window_manager_window_has_dialog(_window_channel_priority_dialog, k_window_channel_shared_window,
			_dialog_reconnect_controller_4))
	{
		return true;
	}
	return false;
}

/* Opens the dialog that asks a player to plug a required controller back in.
   Of the controllers flagged by controller_flag_for_reconnect, only the one with the lowest index
   can open it. Requesting the dialog pauses the campaign and its sound unless game time is already
   paused. */
// @retail 0x18f9be
void controller_reconnect_dialog_update(void)
{
	dword index;

	for (index = 0; index < k_player_slot_count; index++)
	{
		if (g_player_slots.reconnect[index])
		{
			if (!controller_reconnect_dialog_is_shown() && controller_reconnect_dialog_allowed())
			{
				short map_type;

				dialog_ok_show(_window_channel_priority_dialog, controller_dialog_id(index),
					k_window_channel_shared_window, 1 << index, controller_reconnect_dialog_accepted,
					controller_reconnect_dialog_on_update);
				map_type = g_scenario ? g_scenario->type : NONE;
				if (map_type == _map_type_campaign && !(byte)game_time_is_paused())
				{
					g_game_time_globals->is_paused = true;
					sound_system_pause_or_resume(_sound_pause_request_pause);
				}
			}
			return;
		}
	}
}

// Gets the scenario path of the remembered or default campaign level, or an empty string.
// @retail 0x191117
char const *player_slots_campaign_level_path(void)
{
	long map_id = player_slots_get_campaign_level();

	if (map_id != NONE)
	{
		char const *path = level_get_scenario_path(k_main_campaign_id, map_id);

		if (path)
			return path;
	}

	return "";
}

// Sends the player's changed status to friends if the console is logged on and the player is not a guest.
// player_slots_update calls this for slots with an online user.
// Sets the playing and joinable flags only with a session. The playing flag requires a multiplayer mode.
// @retail 0x190f9b
void player_slot_update_friends_status(long index)
{
	if (!player_slot_is_guest(index) && online_is_logged_on())
	{
		s_player_slot_view *controller = controller_get(index);
		// The online service takes the session ID bytes as an XNKID.
		XNKID const *session_id = (XNKID const *)network_session_interface_get_listing_id();
		// The low bit advertises online status. Voice availability is independent.
		dword flags = !controller->profile.appear_offline;

		if (!session_id)
		{
			if (controller->has_session)
			{
				memset(controller->session_id, 0, sizeof(controller->session_id));
				controller->has_session = false;
				controller->friends_status_changed = true;
			}
		}
		else
		{
			if (!controller->has_session || memcmp(controller->session_id, session_id,
				sizeof(controller->session_id)) != 0)
			{
				controller->has_session = true;
				*(XNKID *)controller->session_id = *session_id;
				controller->friends_status_changed = true;
			}
			if (controller->presence.multiplayer_mode)
				flags |= XONLINE_FRIENDSTATE_FLAG_PLAYING;
			if (session_party_can_add_player())
				flags |= XONLINE_FRIENDSTATE_FLAG_JOINABLE;
		}
		if (voice_port_can_talk(index))
			flags |= XONLINE_FRIENDSTATE_FLAG_VOICE;
		if (controller->friends_status_flags != flags)
		{
			controller->friends_status_flags = flags;
			controller->friends_status_changed = true;
		}
		if (controller->friends_status_changed)
		{
			online_set_notification_state(controller->has_session ? (XNKID const *)controller->session_id : NULL, index,
				(BYTE *)&controller->presence, controller->friends_status_flags);
			controller->friends_status_changed = false;
		}
	}
}
