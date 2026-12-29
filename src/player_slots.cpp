// @flags /O1 /Oi /Gr
/* Manages the four local player slots, finds and counts players, and reads their clan records.
   Signing in links a controller's profile to a network session user. The slot tracks profile
   changes so they can be saved after play.
   Start at player_slot_set_profile for sign-in and player_slot_change_profile for changes during play.
   Use player_slot_find_signed_in to find the first signed-in player, player_slot_find_session_user
   to find a player by session user index and player_slot_find_online_user to search the logon users. */

#include "player_slots.h"
#include "saved_game_storage.h"
#include <string.h>
#include <new>
#include "player_slot_state.h"
#include "saved_game_profile_references.h"
#include "network_voice.h"
#include "saved_game_locations.h"
#include "online_mutelist.h"
#include "game_loop_status.h"
#include "saved_game_profile_writer.h"
#include "session_local_users.h"

// This file also uses the storage that follows the four slots.
#undef g_player_slots

// Returns the start of the four-slot array. Each record includes the controller flags, profile and account.
static inline s_player_slot_view *player_slots(void)
{
	return (s_player_slot_view *)g_player_slots.slots;
}

/* Returns the next slot index, or NONE for the last slot or for NONE.
   player_slot_iterate_next starts at zero for NONE. */
static inline long player_slot_next(long index)
{
	long next = NONE;

	if (index >= 0 && index < k_player_slot_count - 1)
	{
		next = index + 1;
	}
	return next;
}

/* Returns the slot at index, or NULL for NONE. Unlike indexing player_slots(), this accepts NONE.
   The definition is in player_slot_get.cpp. */
s_player_slot_view *player_slot_get(long index);

/* Constructs only sign_in_profile. The other fields retain their contents. */
// @retail 0x18f564
s_player_slot_view::s_player_slot_view()
{
}

// Constructs the four slots in the storage that the caller supplies.
// @retail 0x18f548
s_player_slot_view *__stdcall player_slots_construct(s_player_slot_view *slots)
{
	__assume(slots != 0);
	return new (slots) s_player_slot_view[k_player_slot_count];
}

// Tells whether a gamepad is plugged in for the controller.
// @retail 0x18f8b8
bool controller_is_connected(short index)
{
	// The controller index is read through a pointer to match the original's code.
	short const *index_reference = &index;
	return g_input_globals.gamepads[*index_reference] != 0;
}

/* Returns the signed-in slot for this session user, or NONE if there is no match. */
// @retail 0x18f8ce
long player_slot_find_session_user(long session_user_index)
{
	long result = NONE;

	if (session_user_index != NONE)
	{
		long index = 0;
		do
		{
			if (TEST_FIELD_BIT(player_slots()[index].signed_in) &&
				player_slots()[index].session_user_index == session_user_index)
			{
				result = index;
				break;
			}
			index = player_slot_next(index);
		} while (index != NONE);
	}
	return result;
}

/* Counts every slot with a signed-in profile, including offline players and guests. */
// @retail 0x18f911
short player_slot_count_active(void)
{
	short count = 0;
	long index = 0;

	do
	{
		if (TEST_FIELD_BIT(player_slots()[index].signed_in))
		{
			count++;
		}
		index = player_slot_iterate_next(index);
	} while (index != NONE);
	return count;
}

/* Counts the signed-in slots, including offline players, except those whose stored online user is a guest. */
// @retail 0x18f93a
short player_slot_count_signed_in_non_guests(void)
{
	short count = 0;
	long index = 0;

	do
	{
		if (TEST_FIELD_BIT(player_slots()[index].signed_in) && !player_slot_is_guest(index))
		{
			count++;
		}
		index = player_slot_iterate_next(index);
	} while (index != NONE);
	return count;
}

/* Returns the first signed-in slot index or NONE. The mode (e_signed_in_player) determines whether guests count. */
// @retail 0x18fa4d
long player_slot_find_signed_in(long mode)
{
	long result = NONE;
	long index = 0;

	do
	{
		bool guest = false;
		if (mode == _signed_in_player_not_guest)
		{
			guest = player_slot_is_guest(index);
		}
		if (TEST_FIELD_BIT(player_slots()[index].signed_in) && !guest)
		{
			result = index;
			break;
		}
		index = player_slot_iterate_next(index);
	} while (index != NONE);
	return result;
}

/* Returns the first non-guest slot with a user ID, a gamertag and no error, or NONE.
   The guest check uses the slot's stored user. The other checks use the supplied array. */
// @retail 0x18fa94
long player_slot_find_online_user(XONLINE_USER *users)
{
	long result = NONE;
	long index = 0;

	do
	{
		if (users[index].xuid.qwUserID != 0 && users[index].szGamertag[0] && SUCCEEDED(users[index].hr) &&
			!player_slot_is_guest(index))
		{
			result = index;
			break;
		}
		index = player_slot_iterate_next(index);
	} while (index != NONE);
	return result;
}

/* Returns a slot index only if exactly one slot is signed in. Otherwise returns NONE. */
// @retail 0x18fada
long player_slot_get_single_signed_in_slot(void)
{
	long count;
	long result;
	long index;

	result = NONE;
	count = 0;
	index = 0;

	do
	{
		if (player_slots()[index].flags & _player_slot_flag_signed_in)
		{
			count++;
			result = index;
		}
		index = player_slot_iterate_next(index);
	} while (index != NONE);

	return count == 1 ? result : NONE;
}

/* Returns the profile file index of the sole signed-in slot, or NONE. */
// @retail 0x18fb0d
long player_slot_get_single_profile_index(void)
{
	long result = NONE;
	long index = player_slot_get_single_signed_in_slot();

	if (index != NONE)
	{
		s_player_slot_view *slot = &player_slots()[index];
		if (slot->flags & _player_slot_flag_signed_in)
		{
			result = slot->profile_index;
		}
	}
	return result;
}

/* Copies the profile and file index. A slot index of NONE or a signed-out slot yields zeros and NONE. */
// @retail 0x18fc44
void player_slot_get_profile(long index, s_player_profile *profile, long *profile_index)
{
	s_player_slot_view *slot = player_slot_get(index);

	if (slot && (slot->flags & _player_slot_flag_signed_in))
	{
		*profile = slot->profile;
		*profile_index = slot->profile_index;
	}
	else
	{
		memset(profile, 0, sizeof(*profile));
		*profile_index = NONE;
	}
}

/* Tells whether a signed-in slot uses the saved profile. Built-in profiles held in memory never count as in use. */
// @retail 0x18fc75
bool player_slot_profile_in_use(long profile_index)
{
	bool result = false;

	for (long index = 0; !result && index != NONE; index = player_slot_next(index))
	{
		s_player_slot_view *slot = &player_slots()[index];
		if (slot->flags & _player_slot_flag_signed_in)
		{
			result = !TEST_FIELD_BIT(slot->is_builtin_profile) && slot->profile_index == profile_index;
		}
	}
	return result;
}

/* Gets the slot's team, or NONE if it is unassigned. A signed-out slot gives its stored team. */
// @retail 0x18fd7c
long player_slot_get_team(long index)
{
	long result = NONE;
	s_player_slot_view *slot = &player_slots()[index];

	if (slot)
	{
		result = slot->team;
	}
	return result;
}

/* Copies the slot's stored online user, an XONLINE_USER, without checking that the slot is online. */
// @retail 0x18ff47
void player_slot_get_online_user(long controller_index, dword *user)
{
	s_player_slot_view *slot = &player_slots()[controller_index];
	*(XONLINE_USER *)user = slot->user;
}

/* Tells whether the slot's clan lookup or member lookup is still under way. */
// @retail 0x18ff64
bool player_slot_live_tasks_pending(long index)
{
	s_player_slot_view *slot = &player_slots()[index];

	return slot->clan_task != NONE || slot->clan_member_task != NONE;
}

/* Returns true and copies the clan record if the clan ID is nonzero.
   A zero clan ID clears the output and returns false. */
// @retail 0x18ff88
bool player_slot_get_clan(long index, s_local_clan_info *clan)
{
	s_player_slot_view *slot = &player_slots()[index];
	bool valid = slot->clan.clan_id != 0;

	if (valid)
	{
		*clan = slot->clan;
	}
	else
	{
		memset(clan, 0, sizeof(*clan));
	}
	return valid;
}

/* Returns true and copies the user's membership record if the clan ID is set, even while the
   member lookup is pending. A zero clan ID clears the output and returns false. */
// @retail 0x18ffc3
bool player_slot_get_clan_roster_entry(long controller_index, s_player_clan_roster_entry *membership)
{
	s_player_slot_view *slot = &player_slots()[controller_index];
	bool valid = slot->clan.clan_id != 0;

	if (valid)
	{
		*membership = slot->clan_roster_entry;
	}
	else
	{
		memset(membership, 0, sizeof(*membership));
	}
	return valid;
}

/* local_user_identifier_build makes the ID of a player without an online account from the machine's
   Ethernet address and the slot index. The definition is in local_user_identity.cpp. */
struct s_local_user_identifier;

inline void local_user_identifier_build(s_local_user_identifier *identifier, long index);

/* Signs the slot in with the given profile or updates its profile, name, gamepad settings and voice settings.
   A new sign-in allocates a session user with a local ID. Online sign-in replaces that ID later.
   Only a new sign-in or a change of file index updates signed_in_profiles, the list of signed-in
   profiles with a file index that saved game storage keeps. */
// @retail 0x18fb34
void __stdcall player_slot_set_profile(long index, s_player_profile_settings *settings, long profile_index)
{
	s_player_slot_view *slot = &player_slots()[index];
	bool update_profile_references = !(slot->flags & _player_slot_flag_signed_in) || slot->profile_index != profile_index;

	if (!(slot->flags & _player_slot_flag_signed_in))
	{
		local_user_identifier_build((s_local_user_identifier *)&slot->xuid, index);
		slot->session_user_index = network_session_interface_allocate_user((dword *)&slot->xuid);
		slot->profile_index = NONE;
	}
	if (update_profile_references && slot->profile_index != NONE)
	{
		saved_game_forget_profile_index(slot->profile_index);
	}
	// The slot and the menu use different views of the same profile bytes.
	slot->profile = *(s_player_profile *)settings;
	slot->flags |= _player_slot_flag_signed_in;
	slot->profile_index = profile_index;
	player_slot_apply_gamepad_settings(index);
	player_slot_update_name(index);
	if (update_profile_references && slot->profile_index != NONE)
	{
		g_saved_game_storage_globals.signed_in_profiles.count++;
		g_saved_game_storage_globals.signed_in_profiles.entries
			[g_saved_game_storage_globals.signed_in_profiles.count - 1].file_index = (void *)slot->profile_index;
	}
	voice_apply_player_voice_mask(settings->voice_mask, index);
	voice_set_port_output(index, settings->voice_output);
}

/* Updates saved game storage and looks up each signed-in profile's file index again if it has one.
   A file index belongs to one generation of the save cache, so a new cache needs new indices. An index
   that cannot be recovered becomes NONE. Then clears has_retained_locations, because the locations
   kept from the old cache are no longer needed. */
// @retail 0x18f5e3
void player_slots_refresh_profile_indices()
{
	saved_game_storage_update();
	long index = 0;
	do
	{
		s_player_slot_view *slot = &player_slots()[index];
		if (slot->flags & _player_slot_flag_signed_in)
		{
			long *profile_index = &slot->profile_index;
			if (*profile_index != NONE)
				*profile_index = saved_game_refresh_profile_index(*profile_index);
		}
		index = player_slot_iterate_next(index);
	} while (index != NONE);
	g_saved_game_storage_globals.has_retained_locations = 0;
}

/* Clears all of s_player_slots_storage, including queued menu events and reconnect flags.
   Each slot starts signed out with no session user or clan tasks. */
// @retail 0x18f58c
void player_slots_initialize()
{
	// This also zeroes controller_index and profile_index in each sign_in_profile, which the
	// constructor set to NONE, as in the original.
	memset(&g_player_slots, 0, (long)sizeof(s_player_slots_storage));
	long index = 0;
	do
	{
		s_player_slot_view *slot = &player_slots()[index];
		slot->session_user_index = NONE;
		slot->clan_task = NONE;
		slot->clan_member_task = NONE;
		online_mutelist_reset(index);
		player_slot_sign_out(index);
		index = player_slot_iterate_next(index);
	} while (index != NONE);
	g_player_slots.menu_input_blocked = false;
}

void __stdcall player_slot_store_profile(long index, s_player_profile_settings *settings, long profile_index);

/* Applies changed settings to a signed-in slot. During play the slot marks them as unsaved for later.
   In the main menu or outside a game it requests a save at once if the profile has a file index.
   This also saves earlier unsaved changes. */
// @retail 0x18fcc4
void __stdcall player_slot_change_profile(long index, s_player_profile *profile, long profile_index)
{
	if (game_loop_running() && g_current_game->game_mode != _game_mode_main_menu)
	{
		s_player_slot_view *slot = &player_slots()[index];
		if ((slot->flags & _player_slot_flag_signed_in) && memcmp(&slot->profile, profile, sizeof(s_player_profile)))
		{
			player_slot_set_profile(index, (s_player_profile_settings *)profile, profile_index);
			slot->flags |= _player_slot_flag_profile_unsaved;
		}
	}
	else
		player_slot_store_profile(index, (s_player_profile_settings *)profile, profile_index);
}

/* Applies changed or unsaved settings to a signed-in slot and requests a save if the profile has a file index.
   The unsaved flag clears without waiting for the save to finish, and also if there is no file index. */
// @retail 0x18fd20
void __stdcall player_slot_store_profile(long index, s_player_profile_settings *settings, long profile_index)
{
	s_player_slot_view *slot = &player_slots()[index];
	if (slot->flags & _player_slot_flag_signed_in)
	{
		if ((slot->flags & _player_slot_flag_profile_unsaved) ||
			memcmp(&slot->profile, settings, sizeof(s_player_profile)))
		{
			player_slot_set_profile(index, settings, profile_index);
			if (profile_index != NONE)
				// Zero requests a single save outside a batch.
				player_game_store_profile(index, profile_index, settings, 0);
			slot->flags &= ~_player_slot_flag_profile_unsaved;
		}
	}
}
