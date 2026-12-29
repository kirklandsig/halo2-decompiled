/* The four local player slots (g_player_slots), one for each controller. A slot connects its profile to the
   session, remembers campaign progress and tells friends what the player is doing. The controller functions
   send input to the menus and ask players to reconnect missing gamepads.
   A session user is this machine's record of a local player for the network session (session_local_users.h).
   A file index names a saved or built-in profile (saved_game_storage.h). Guest has none, so its index is NONE. */

#ifndef PLAYER_SLOT_STATE_H
#define PLAYER_SLOT_STATE_H

#include "base_definitions.h"

/* Default level for a profile without a file or when no level is available. */
enum { k_default_campaign_level = 1 };

struct s_player_properties;

/* Gets the slot's user ID (XUID) and builds the player's properties for the session, including
   the name, colors and team. Either output may be NULL. A non-null xuid must have room for
   a full XUID. Starts with the session's current properties or defaults, then fills in the
   slot's settings. Keeps an unassigned team as NONE and clamps other team numbers to 0 through 16. */
void __fastcall player_slot_get_session_record(long index, dword *xuid, s_player_properties *record);

/* Stores the session user's record and voice flags for the next roster update.
   Does nothing without a session user. */
void __fastcall player_slot_send_session_record(long index);

/* Clears a signed-in slot's profile and signed-in flag and releases any file index.
   The session user stays. */
void __fastcall player_slot_clear_profile(long index);

/* Updates the display name. Online slots use the gamertag, numbered for guests.
   Offline slots use the signed-in profile's name or an empty string.
   If the slot has a session user, stores the updated record for the next roster update. */
void __fastcall player_slot_update_name(long index);

/* Sets the online flag without changing the stored user. Passing false also refreshes the name. */
void __fastcall player_slot_set_online(long index, bool active);

/* Stores the gamertag in the profile for a signed-in, non-default profile with a file index. */
void __fastcall player_slot_remember_gamertag(long index, char const *name);

/* Tells whether the slot's stored online user is a guest of another account. It makes no difference
   whether the slot is signed in with a profile. */
bool __fastcall player_slot_is_guest(long index);

/* Counts slots marked online whose stored users are not guests. */
short __fastcall player_slots_count_online_accounts(void);

/* Counts other online slots with this slot's stored user ID, even if this slot is offline.
   Returns zero for a guest. The other slots' guest flags do not matter. */
short __fastcall player_slot_count_guests(long controller);

/* Signs out every other online slot with the account holder's user ID.
   Does nothing if the controller belongs to a guest. */
void __fastcall player_slot_sign_out_guests(long controller);

/* Gets a mask of the slots that are signed in with a profile. */
word __fastcall player_slots_signed_in_mask(void);

/* Gets a mask of the slots marked online. */
word __fastcall player_slots_online_mask(void);

/* Returns true if any of the four slots is marked online. */
bool __fastcall player_slots_has_online_user(void);

/* Gets the name of the slot's player, or NULL if the slot is not signed in. */
word *__fastcall player_slot_get_name(long index);

/* Gets the matchmaking playlist the slot's profile remembers as chosen last, or NONE. */
long __fastcall player_slot_get_last_playlist(long index);

/* Remembers the chosen matchmaking playlist only for a signed-in profile. */
void __fastcall player_slot_set_last_playlist(long index, long playlist_index);

/* Packs activity, multiplayer mode, privacy and elapsed minutes for online players' friends.
   Does nothing for an offline slot.
   The state is the activity. s_online_presence_source in online_presence.h lists its values and the modes.
   Pass zero for lobby_privacy without a party or after this machine starts leaving it.
   Otherwise pass session_lobby_get_privacy() plus one.
   Positive state_minutes override session_minutes. Marks changes to the packed value for sending. */
void __fastcall player_slot_set_presence(
	long index, long state, long multiplayer_mode, long lobby_privacy, short state_minutes, short session_minutes);

/* Remembers the last chosen campaign level in global preferences and in each signed-in profile
   with a file index. Only the preferences store NONE. */
void __fastcall player_slots_set_campaign_level(long map_id);

/* Sets the saved campaign flag for a signed-in profile with a file index.
   The caller can set it before the save finishes. */
void __fastcall player_slot_mark_campaign_saved(long index);

/* Returns true for a signed-in profile with a file index and the saved campaign flag.
   The save may still be running. */
bool __fastcall player_slot_has_saved_campaign(long index);

/* Writes the highest recognized campaign map ID reached to best_map_id and its difficulty
   to best_difficulty. Ties favor the harder difficulty. Writes NONE and normal difficulty
   if the slot is signed out, the profile has no file index or no level is recognized. */
void __fastcall player_slot_get_furthest_level(long index, long *best_map_id, long *best_difficulty);

/* Returns the furthest campaign level among signed-in profiles with file indices, or NONE. */
long __fastcall player_slots_get_furthest_level(void);

/* Opens the profile picker or warns if the window manager requires online play and the network is down.
   Set online to request online sign-in, which may open the account picker or a passcode prompt.
   If the network is down after an existing profile loads, the online picker closes without signing in. */
void __fastcall player_slot_open_profile_screen(long controller, bool online);

/* Loads the profile once for its name and again for sign-in. Regardless of either result, opens the
   account picker if logged on or if the network is running and no slot is signed in.
   Otherwise local sign-in requires a successful second load and a file index other than NONE. */
void __fastcall player_slot_sign_in_profile(long controller, long profile_index);

/* Ends the logon, signs every slot out and starts leaving both network sessions, the party and the match. */
void __fastcall player_slots_sign_out_all(void);

/* Returns true if the slot's player has permission to use voice. System Link always allows it.
   Otherwise the current logon must list a non-guest user with a nonzero ID and no voice restriction. */
bool __fastcall player_slot_can_use_voice(long index);

/* Looks up the slot's clan again. Cancels both lookups that are under way and clears the clan record.
   Only online account holders start a new lookup, whose results player_slots_update collects. */
void __fastcall player_slot_refresh_clan(long index);

/* Sends button presses and directions from connected controllers to the menus.
   The first new button press outside the directional pad ends the scan.
   Directions allow the scan to continue and repeat after 250 milliseconds when held.
   Pass the window manager time in milliseconds. */
void __fastcall controllers_update_menu_input(dword time);

/* Closes the online tasks that look up the slot's clan and its members. */
void __fastcall player_slot_dispose_online_tasks(long index);

/* Clears the slot's online user, clan and presence, and goes back to the profile's name. */
void __fastcall player_slot_clear_online_user(long index);

/* Clears the online user, session user, profile and name when the player signs out. */
void __fastcall player_slot_sign_out(long index);

/* Saves changed profiles of signed-in slots with file indices and waits for the writes.
   The unsaved flags stay set. */
void __fastcall player_slots_save_changed_profiles(void);

/* Saves changed signed-in profiles with file indices. Pass the address of a
   c_saved_game_request_group or zero for separate saves. Saves run synchronously
   if request allocation fails or a separate background write cannot start. */
void __fastcall player_slots_start_saving_profiles(long request_group);

/* Sets up the gamepad as the profile wants it. A button layout other than the default changes two entries of the
   default map. */
void __fastcall player_slot_apply_gamepad_settings(long index);

/* Returns the index of the controller's window. Controllers 0 through 3 have windows with the
   same numbers. Any other value selects the shared window. */
long __fastcall controller_get_window_index(long controller);

/* Gets the campaign level chosen last. Uses the first signed-in profile's level, or the default level
   for a profile without a file. With no signed-in slot or a stored level of NONE, tries the global
   preference, then the default. */
long __fastcall player_slots_get_campaign_level(void);

/* Notes that an unplugged controller must be plugged in again, if its slot is signed in or a window needs
   it. */
void __fastcall controller_flag_for_reconnect(long index);

/* Requests the dialog that asks a player to plug a required controller back in.
   Only the flagged controller with the lowest index can request the dialog.
   Does nothing while such a dialog is open or pending, or while a cutscene defers it.
   The request pauses the campaign and its sound unless game time is already paused. */
void __fastcall controller_reconnect_dialog_update(void);

/* Gets the scenario path of the level that player_slots_get_campaign_level gives, or an empty string. */
char const *__fastcall player_slots_campaign_level_path(void);

/* Sends non-guests' status changes to friends while logged on. Playing and joinable require
   a listing ID, which the party has while it stands in the online listings of games.
   Playing also needs a multiplayer mode, and joinable needs room for a player.
   Voice and online status are independent of the listing. */
void __fastcall player_slot_update_friends_status(long index);

#endif
