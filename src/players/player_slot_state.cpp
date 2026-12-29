// @flags /O1 /Oi /arch:SSE /Gr
/* Keeps the four local player slots (g_player_slots). Each controller has one, with the profile and the online
   account of its player. They determine what the network session and friends see. The profile also records
   campaign progress and gamepad settings.
   This file also handles profile sign-in and sign-out, voice permissions, clan lookups and profile saves,
   sends the controllers' input to the menus and asks for a missing controller to be plugged in again.
   A session user is one of the four local users that the session interface keeps (session_local_users.h). A file
   index names a saved or built-in profile (saved_game_storage.h). session_user_index is NONE without a session
   user. A signed-in slot's profile_index is NONE if its profile has no file index.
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

// A macro in globals.h makes g_player_slots mean only the four slots. Without it the name means the whole
// s_player_slots_storage. This file also uses the reconnect flags in that record.
#undef g_player_slots

enum
{
	/* Menu threshold for either left stick axis, about 90 percent of full travel. */
	k_menu_stick_threshold = 0x7332,
	k_full_stick_deflection = 0x7fff,
	/* How long a stick or a directional pad button has to be held to act once more. */
	k_menu_repeat_milliseconds = 250,

	// Stick events use the first value beyond the button range.
	k_menu_event_value_stick = k_all_gamepad_buttons_count,

	k_look_sensitivity_setting_count = k_highest_look_sensitivity - k_lowest_look_sensitivity + 1,

	// One more than the highest team that fits in the four bits that player_properties_encode writes.
	k_highest_requested_team = 16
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
// Many flag tests below call it again although a pointer to the same slot is at hand. Both reach the same record.
inline s_player_slot_view *controller_slot_get(long index)
{
	return (s_player_slot_view *)&g_player_slots.slots[index];
}

// Goes on to the next controller, or gives NONE after the last one. player_slot_iterate_next does the same but
// starts over at zero for NONE.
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

/* Gets the slot's user ID and builds its player properties from the session's current values or defaults.
   Either output may be NULL. The xuid buffer must hold a full XUID.
   Keeps NONE for an unassigned team and clamps other team numbers to 0 through 16, although session messages
   carry only 0 through 15. In team games the party host limits assigned team numbers to 0 through 7. */
// @retail 0x18fd94
void player_slot_get_session_record(long index, dword *xuid, s_player_properties *record)
{
	s_player_slot_view *slot = controller_slot_get(index);
	bool session_user_index_in_range = slot->session_user_index >= 0 &&
		slot->session_user_index < k_player_slot_count;

	if (xuid)
	{
		memcpy(xuid, &slot->xuid, sizeof(slot->xuid));
	}
	if (record)
	{
		long controller_index;
		long voice_flags;
		long team;

		// A successful lookup preserves the matchmaking fields that the slot does not supply.
		player_configuration_reset(record);
		if (!session_user_index_in_range || !network_session_interface_get_user_properties(
			slot->session_user_index, &controller_index, (byte *)record, &voice_flags))
		{
			player_configuration_reset(record);
		}

		// Use the slot's current display name and the profile's appearance.
		unicode_string_copy(record->name, slot->name, k_session_player_name_length);
		memcpy(record->appearance, slot->profile.appearance_words, sizeof(record->appearance));
		if (slot->clan.xuid.qwUserID != 0)
		{
			*(XUID *)record->clan_id = slot->clan.xuid;
			memcpy(record->clan_name, slot->clan.name, sizeof(record->clan_name));
		}
		else
		{
			memset(record->clan_id, 0, sizeof(record->clan_id));
			memset(record->clan_name, 0, sizeof(record->clan_name));
		}
		record->handicap = (char)slot->handicap;
		record->has_reached_betrayal_limit = slot->betrayal_limit_reached;
		record->access_level = (char)slot->bungienet_user_level;
		team = slot->team;
		if (team == NONE)
		{
			record->team = (char)team;
		}
		else
		{
			if (team < 0)
				team = 0;
			else if (team > k_highest_requested_team)
				team = k_highest_requested_team;
			record->team = (char)team;
		}
	}
}

/* Stores the slot's record and voice state for the next roster update if it has a session user. */
// @retail 0x18fe9e
void player_slot_send_session_record(long index)
{
	s_player_slot_view *slot = controller_slot_get(index);

	if (slot->session_user_index != NONE)
	{
		s_player_properties record;
		dword xuid[sizeof(XUID) / sizeof(dword)];

		player_slot_get_session_record(index, xuid, &record);
		network_session_interface_set_user_properties(slot->session_user_index, index, (byte *)&record,
			voice_get_controller_voice_state(index));
	}
}

void __stdcall player_slot_change_profile(long controller, s_player_profile *profile, long profile_index);

/* Clears a signed-in slot's profile and signed-in flag and releases any file index.
   The session user stays. */
// @retail 0x18fc08
void player_slot_clear_profile(long index)
{
	s_player_slot_view *slot = controller_slot_get(index);

	if (slot->signed_in)
	{
		if (slot->profile_index != NONE)
			saved_game_forget_profile_index(slot->profile_index);
		memset(&slot->profile, 0, sizeof(slot->profile));
		slot->signed_in = false;
		slot->profile_index = NONE;
	}
}

/* Updates the display name and any session user record. Online slots use the gamertag,
   numbered for guests or blank if the guest format is missing. Other slots use the
   signed-in profile's name or an empty string. */
// @retail 0x190eb3
void player_slot_update_name(long index)
{
	s_player_slot_view *slot = controller_slot_get(index);

	if (TEST_FIELD_BIT(controller_slot_get(index)->live))
	{
		XONLINE_USER *user = &slot->user;
		XUID const *xuid = online_user_get_xuid(user);

		if (xuid->dwUserFlags & k_user_guest_number_mask)
		{
			long guest_number = (char)online_user_get_xuid(user)->dwUserFlags & (long)k_user_guest_number_mask;
			word guest_format[k_ui_text_capacity];

			guest_format[0] = 0;
			ui_definition_get_string(_text_guest_of_account, guest_format);
			unicode_string_snprintf(slot->name, k_session_player_name_length, guest_format, (short)guest_number,
				online_user_get_gamertag(user));
		}
		else
		{
			unicode_string_snprintf(slot->name, k_session_player_name_length, (const word *)L"%hs",
				online_user_get_gamertag(user));
		}
	}
	else if (TEST_FIELD_BIT(controller_slot_get(index)->signed_in))
	{
		unicode_string_copy(slot->name, slot->profile.name_words, k_session_player_name_length);
	}
	else
	{
		slot->name[0] = 0;
	}
	player_slot_send_session_record(index);
}

// Sets the slot's online flag. Clearing it refreshes the display name but keeps the stored online user.
// @retail 0x190074
void player_slot_set_online(long index, bool active)
{
	s_player_slot_view *slot = controller_slot_get(index);

	if (active)
		slot->live = true;
	else
		slot->live = false;
	if (!active)
		player_slot_update_name(index);
}

/* Copies the online user and refreshes the display name using the slot's current online flag.
   Allocates a session user if needed before assigning the online ID. */
// @retail 0x18fee9
void player_slot_set_online_user(XONLINE_USER const *user, long index)
{
	s_player_slot_view *slot = controller_slot_get(index);

	slot->user = *user;
	player_slot_update_name(index);
	if (slot->session_user_index == NONE)
	{
		slot->session_user_index = network_session_interface_allocate_user((dword *)&slot->xuid);
	}
	memcpy(&slot->xuid, online_user_get_xuid(&slot->user), sizeof(slot->xuid));
	network_session_interface_set_user_xuid(slot->session_user_index, &slot->xuid);
}

// Stores the gamertag in the profile for a signed-in, non-default profile with a file index.
// @retail 0x190001
void player_slot_remember_gamertag(long index, char const *name)
{
	if (TEST_FIELD_BIT(controller_slot_get(index)->signed_in) &&
		!TEST_FIELD_BIT(controller_slot_get(index)->profile.is_default))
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
	XUID const *xuid = online_user_get_xuid(&controller_slot_get(index)->user);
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
		if (TEST_FIELD_BIT(controller_slot_get(index)->live) && !player_slot_is_guest(index))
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
				s_player_slot_view *other = controller_slot_get(index);

				if (TEST_FIELD_BIT(controller_slot_get(index)->live))
				{
					XUID const *own_xuid = online_user_get_xuid(&controller_slot_get(controller)->user);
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
				s_player_slot_view *other = controller_slot_get(index);

				if (TEST_FIELD_BIT(controller_slot_get(index)->live))
				{
					XUID const *own_xuid = online_user_get_xuid(&controller_slot_get(controller)->user);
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
		if (TEST_FIELD_BIT(controller_slot_get(index)->signed_in))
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
		if (TEST_FIELD_BIT(controller_slot_get(index)->live))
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
		if (TEST_FIELD_BIT(controller_slot_get(index)->live))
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

	if (TEST_FIELD_BIT(controller_slot_get(index)->signed_in))
	{
		result = controller_slot_get(index)->name;
	}
	return result;
}

// Gets the matchmaking playlist the slot's profile remembers as chosen last, or NONE.
// @retail 0x1902de
long player_slot_get_last_playlist(long index)
{
	long result = NONE;

	if (TEST_FIELD_BIT(controller_slot_get(index)->signed_in))
	{
		result = controller_slot_get(index)->profile.last_playlist_index;
	}
	return result;
}

// Remembers the chosen matchmaking playlist only if the slot is signed in.
// @retail 0x1902fc
void player_slot_set_last_playlist(long index, long playlist_index)
{
	if (TEST_FIELD_BIT(controller_slot_get(index)->signed_in))
	{
		s_player_profile profile;
		long profile_index;

		player_slot_get_profile(index, &profile, &profile_index);
		profile.last_playlist_index = playlist_index;
		player_slot_change_profile(index, &profile, profile_index);
	}
}

// Packs an online slot's presence, what friends see of the player's activity, and marks it for sending if it changes.
// state is the activity. s_online_presence_source (online_presence.h) tells what state and multiplayer_mode can be.
// @retail 0x19034d
void player_slot_set_presence(long index, long state, long multiplayer_mode, long lobby_privacy, short state_minutes,
	short session_minutes)
{
	s_player_slot_view *slot = controller_slot_get(index);

	if (TEST_FIELD_BIT(controller_slot_get(index)->live))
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
		if (memcmp(&slot->presence, packed_presence, sizeof(slot->presence)) != 0)
		{
			slot->presence = *packed_presence;
			slot->friends_status_changed = true;
		}
	}
}

// Remembers the last chosen campaign level in a profile with a file index, ignoring NONE.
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

// Records the campaign level in global preferences and signed-in profiles with file indices.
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

/* Records a higher map ID for this difficulty if the profile has a file index.
   Skips NONE but accepts IDs outside the campaign catalog. */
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

// Returns the profile's last campaign level (possibly NONE), or the default if it has no file index.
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

/* Returns the highest recognized campaign map ID among signed-in profiles with file indices, or NONE. */
// @retail 0x190565
long player_slots_get_furthest_level(void)
{
	long furthest_map_id = NONE;
	long index;

	for (index = 0; index != NONE; index = controller_next(index))
	{
		if (TEST_FIELD_BIT(controller_slot_get(index)->signed_in))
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

// Opens the profile picker or warns if the window manager requires online play and the network is down.
// The online argument selects whether choosing a profile requests online sign-in.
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

/* Starts sign-in with the chosen profile. Loads it once for the name in preferences and again for sign-in.
   Opens the account picker if logged on or if the network is running and no slot is signed in.
   Otherwise local sign-in requires a successful second load and a file index, then saves the name again. */
// @retail 0x19060a
void player_slot_sign_in_profile(long controller, long profile_index)
{
	bool select_account;
	s_player_profile_settings settings;
	s_player_slot_profile *pending_sign_in;

	if (online_is_logged_on() || (transport_is_started() && !player_slot_count_active()))
		select_account = true;
	else
		select_account = false;
	pending_sign_in = player_slot_profile_get(controller);
	// As in the original, a failed read passes an uninitialized name with a final zero to preferences.
	player_profile_load(profile_index, &settings);
	pending_sign_in->initialize(controller);
	pending_sign_in->load_profile(profile_index);
	global_preferences_set_profile_name(controller, (wchar_t const *)settings.name);
	if (select_account)
	{
		s_screen_parameters parameters;

		parameters.unused0c = 0;
		screen_parameters_initialize(&parameters,
			(long)(k_screen_skips_history_flag | k_screen_clears_history_flag), 0, 1 << controller,
			_window_channel_submenu, k_window_channel_shared_window, (long)online_open_account_picker);
		parameters.load(&parameters);
	}
	else
	{
		pending_sign_in->sign_in(NULL);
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

/* Ends the logon, signs every slot out and starts leaving both network sessions, the party and the match. */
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

// Refreshes the slot's clan by canceling both lookups and clearing the clan and member records.
// Only online non-guests start a new lookup. player_slots_update collects the results.
// @retail 0x190728
void player_slot_refresh_clan(long index)
{
	s_player_slot_view *slot = controller_slot_get(index);

	if (slot->clan_task != NONE)
	{
		online_task_close(slot->clan_task);
		slot->clan_task = NONE;
	}
	if (slot->clan_member_task != NONE)
	{
		online_task_close(slot->clan_member_task);
		slot->clan_member_task = NONE;
	}
	memset(&slot->clan, 0, sizeof(slot->clan));
	memset(&slot->clan_roster_entry, 0, sizeof(slot->clan_roster_entry));
	if (TEST_FIELD_BIT(controller_slot_get(index)->live) && !player_slot_is_guest(index))
	{
		slot->clan_task = online_teams_enumerate(index, online_user_get_xuid(&slot->user));
	}
}

// The separate declaration enables inlining in the menu input loop.
inline bool controller_button_pressed_or_held(byte frames_down, word msec_down);

// Returns true on the first frame of a press or after the button has been held for 250 milliseconds.
// Only the directional pad uses this test. It times the first repeat, and controller_send_direction_event the rest.
// @retail 0x1907bf
bool controller_button_pressed_or_held(byte frames_down, word msec_down)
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

// Sends a menu direction when either axis first reaches the threshold or the shared repeat timer expires.
// Horizontal input wins diagonals. Reversing direction alone does not restart the timer.
// Each event identifies the pad button or stick.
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

// Gives a digital button's place in button_frames_down and button_msec_down of the gamepad sample.
// These arrays start with the directional pad, which follows the analog buttons in the button numbers.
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

		// Use the last successful sample, or a blank one if input is suppressed.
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

			if (controller_button_pressed_or_held(state->button_frames_down[DIGITAL_BUTTON(_gamepad_button_pad_right)],
				state->button_msec_down[DIGITAL_BUTTON(_gamepad_button_pad_right)]))
			{
				direction.x = 1;
				direction.y = 0;
				direction_source = _gamepad_button_pad_right;
			}
			else if (controller_button_pressed_or_held(state->button_frames_down[DIGITAL_BUTTON(_gamepad_button_pad_left)],
				state->button_msec_down[DIGITAL_BUTTON(_gamepad_button_pad_left)]))
			{
				direction.x = -1;
				direction.y = 0;
				direction_source = _gamepad_button_pad_left;
			}
			else if (controller_button_pressed_or_held(state->button_frames_down[DIGITAL_BUTTON(_gamepad_button_pad_up)],
				state->button_msec_down[DIGITAL_BUTTON(_gamepad_button_pad_up)]))
			{
				direction.y = 1;
				direction_source = _gamepad_button_pad_up;
				direction.x = 0;
			}
			else if (controller_button_pressed_or_held(state->button_frames_down[DIGITAL_BUTTON(_gamepad_button_pad_down)],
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

		// Send every direction, then send its end once. The first frame without a direction resets the repeat timer.
		// A held pad button also gives no direction between its first frame and 250 milliseconds.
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
	s_player_slot_view *slot = controller_slot_get(index);

	if (slot)
	{
		if (slot->clan_task != NONE)
		{
			online_task_close(slot->clan_task);
			slot->clan_task = NONE;
		}
		if (slot->clan_member_task != NONE)
		{
			online_task_close(slot->clan_member_task);
			slot->clan_member_task = NONE;
		}
	}
}

// Clears the slot's online user, clan and presence, and goes back to the profile's name.
// @retail 0x190da5
void player_slot_clear_online_user(long index)
{
	s_player_slot_view *slot = controller_slot_get(index);

	slot->live = false;
	slot->bungienet_user_level = k_unknown_access_level;
	slot->betrayal_limit_reached = false;
	slot->has_new_messages = false;
	memset(&slot->user, 0, sizeof(slot->user));
	memset(&slot->clan, 0, sizeof(slot->clan));
	memset(&slot->clan_roster_entry, 0, sizeof(slot->clan_roster_entry));
	player_slot_dispose_online_tasks(index);
	slot->friends_status_changed = false;
	memset(&slot->presence, 0, sizeof(slot->presence));
	slot->has_session = false;
	memset(slot->session_id, 0, sizeof(slot->session_id));
	memcpy(slot->name, slot->profile.name_words, sizeof(slot->name));
}

// Signs the slot out. Clears the online user and local session user before releasing the profile and clearing the name.
// Sign-out also resets unknown14 to NONE. The game never reads this field.
// @retail 0x190d4b
void player_slot_sign_out(long index)
{
	s_player_slot_view *slot = controller_slot_get(index);

	player_slot_clear_online_user(index);
	if (slot->session_user_index != NONE)
	{
		network_session_interface_clear_user(slot->session_user_index);
		slot->session_user_index = NONE;
	}
	player_slot_clear_profile(index);
	slot->session_user_index = NONE;
	slot->flags = 0;
	memset(&slot->xuid, 0, sizeof(slot->xuid));
	slot->unknown14 = NONE;
	slot->team = 0;
	slot->handicap = 0;
	slot->name[0] = 0;
}

// Saves changed signed-in profiles with file indices one at a time and leaves the unsaved flags set.
// @retail 0x190e37
void player_slots_save_changed_profiles(void)
{
	long index;

	for (index = 0; index != NONE; index = player_slot_iterate_next(index))
	{
		s_player_slot_view *slot = controller_slot_get(index);

		if ((slot->flags & _player_slot_flag_signed_in) &&
			(slot->flags & _player_slot_flag_profile_unsaved))
		{
			player_profile_store(slot->profile_index, &slot->profile);
		}
	}
}

// Requests saves for changed profiles without clearing the unsaved flags.
// Pass a c_saved_game_request_group address or zero for separate saves.
// A full group drops new requests from tracking. A failed start leaves a tracked request in the group.
// @retail 0x190e71
void player_slots_start_saving_profiles(long request_group)
{
	long index;

	for (index = 0; index != NONE; index = player_slot_iterate_next(index))
	{
		s_player_slot_view *slot = controller_slot_get(index);

		if ((slot->flags & _player_slot_flag_signed_in) &&
			(slot->flags & _player_slot_flag_profile_unsaved))
		{
			// The save request takes the menu view of the same profile bytes.
			player_game_store_profile(index, slot->profile_index,
				(s_player_profile_settings *)&slot->profile, request_group);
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

/* Applies the profile's gamepad settings. Each recognized alternative layout changes two buttons. */
// @retail 0x190c34
void player_slot_apply_gamepad_settings(long index)
{
	// The pointer goes straight to the controller settings to match the original's code.
	s_controller_settings *settings = (s_controller_settings *)&controller_slot_get(index)->profile.controller_flags;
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

// Gets the first signed-in profile's campaign level, or the default if it has no file index.
// With no signed-in slot or a stored level of NONE, tries global preferences, then the default.
// @retail 0x1910d9
long player_slots_get_campaign_level(void)
{
	long index;

	for (index = 0; index != NONE; index = player_slot_iterate_next(index))
	{
		if (TEST_FIELD_BIT(controller_slot_get(index)->signed_in))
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
	if (!TEST_FIELD_BIT(controller_slot_get(index)->signed_in))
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
   until the next dialog update. The callback ignores controller_index. */
// @retail 0x191135
bool __stdcall controller_reconnect_dialog_accepted(long controller_index)
{
	bool result = true;
	long index;

	for (index = 0; index != NONE; index = controller_next(index))
	{
		if ((TEST_FIELD_BIT(controller_slot_get(index)->signed_in) || window_manager_is_controller_required(index)) &&
			!g_input_globals.gamepads[(short)index])
		{
			result = false;
			goto done;
		}
	}
	if (g_current_game->game_mode == _game_mode_campaign_level)
	{
		g_game_time_globals->is_paused = false;
	}
done:
	return result;
}

/* Updates the reconnect dialog and returns false so the update never requests a close.
   Of the missing controllers needed by signed-in slots or windows, only the one with the highest index can answer.
   Even while closing, the dialog pauses campaign play again whether or not a controller is missing. */
// @retail 0x19119c
bool __stdcall controller_reconnect_dialog_on_update(c_ui_screen *screen, long dialog_id)
{
	long index;

	for (index = 0; index != NONE; index = controller_next(index))
	{
		// Only the original compiler needs the cast to volatile.
		s_player_slot_view const *slot = controller_slot_get(index);
		if ((TEST_FIELD_BIT(((s_player_slot_view const volatile *)slot)->signed_in) ||
			window_manager_is_controller_required(index)) && !g_input_globals.gamepads[(short)index])
		{
			((c_dialog_screen *)screen)->set_dialog(controller_dialog_id(index), false);
			screen->set_user_flags(1 << index);
		}
	}
	if (g_current_game->game_mode == _game_mode_campaign_level)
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

/* Requests a reconnect dialog for the flagged controller with the lowest index.
   Does nothing while such a dialog is open or pending, or while controller_reconnect_dialog_allowed
   defers it for a cutscene.
   Even a failed request pauses the campaign clock and requests a sound pause
   unless the clock is active and already paused. */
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
				// The original tests only the low byte of the result.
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

// Sends status changes to friends for non-guests while logged on. player_slots_update calls this for online slots.
// Playing and joinable require a listing ID, which the party has while it stands in the online listings of games.
// Playing also requires a multiplayer mode, and joinable requires room for another player.
// @retail 0x190f9b
void player_slot_update_friends_status(long index)
{
	if (!player_slot_is_guest(index) && online_is_logged_on())
	{
		s_player_slot_view *slot = controller_slot_get(index);
		// The online service takes the session ID bytes as an XNKID.
		XNKID const *session_id = (XNKID const *)network_session_interface_get_listing_id();
		// The low bit advertises online status. Voice availability is independent.
		dword flags = !slot->profile.appear_offline;

		if (!session_id)
		{
			if (slot->has_session)
			{
				memset(slot->session_id, 0, sizeof(slot->session_id));
				slot->has_session = false;
				slot->friends_status_changed = true;
			}
		}
		else
		{
			if (!slot->has_session || memcmp(slot->session_id, session_id,
				sizeof(slot->session_id)) != 0)
			{
				slot->has_session = true;
				*(XNKID *)slot->session_id = *session_id;
				slot->friends_status_changed = true;
			}
			if (slot->presence.multiplayer_mode)
				flags |= XONLINE_FRIENDSTATE_FLAG_PLAYING;
			if (session_party_can_add_player())
				flags |= XONLINE_FRIENDSTATE_FLAG_JOINABLE;
		}
		if (voice_port_can_talk(index))
			flags |= XONLINE_FRIENDSTATE_FLAG_VOICE;
		if (slot->friends_status_flags != flags)
		{
			slot->friends_status_flags = flags;
			slot->friends_status_changed = true;
		}
		if (slot->friends_status_changed)
		{
			online_set_notification_state(slot->has_session ? (XNKID const *)slot->session_id : NULL, index,
				(BYTE *)&slot->presence, slot->friends_status_flags);
			slot->friends_status_changed = false;
		}
	}
}
