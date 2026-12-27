/* Each controller has a slot in g_player_slots. The slot connects its profile to the session,
   remembers campaign progress and tells friends what the player is doing. The controller functions
   send input to the menus and ask players to reconnect missing gamepads. */

#ifndef PLAYER_SLOT_STATE_H
#define PLAYER_SLOT_STATE_H

#include "base_definitions.h"

/* Offered to a player who has not chosen a level. */
enum { k_default_campaign_level = 1 };

struct s_player_properties;

/* Gets the slot's user ID (XUID) and builds the player's properties for the session, including
   the name, colors and team. Either output may be NULL. A non-null xuid must have room for
   a full XUID. Starts with the session's current properties or defaults, then fills in the
   slot's settings. Keeps an unassigned team as NONE and clamps other team numbers to 0 through 16. */
void __fastcall player_slot_get_session_record(long index, dword *xuid, s_player_properties *record);

/* Sends the slot's record and voice flags only if it has a session user. */
void __fastcall player_slot_send_session_record(long index);

/* Takes the profile out of the slot: clears it, releases its file index and clears the signed-in flag.
   The session user stays. */
void __fastcall player_slot_clear_profile(long index);

/* Updates the slot's display name. Online slots use the gamertag, numbered for guests. Other slots use
   the signed-in profile's name or an empty string. If the slot has a session user, the session receives
   the updated record. */
void __fastcall player_slot_update_name(long index);

/* Marks whether the slot has an online user, and renames the slot when it no longer has one. */
void __fastcall player_slot_set_online(long index, bool active);

/* Stores the gamertag in the profile for a signed-in, non-default profile with a file index. */
void __fastcall player_slot_remember_gamertag(long index, char const *name);

/* Tells whether the slot's stored online user is a guest of another account. It makes no difference
   whether the slot is signed in with a profile. */
bool __fastcall player_slot_is_guest(long index);

/* Counts the slots with an online user that is not a guest. */
short __fastcall player_slots_count_online_accounts(void);

/* Counts the other slots whose online user belongs to this slot's account. It is 0 when this slot is
   itself a guest. */
short __fastcall player_slot_count_guests(long controller);

/* Signs out every other online slot with the account holder's user ID.
   Does nothing if the controller belongs to a guest. */
void __fastcall player_slot_sign_out_guests(long controller);

/* Gets a mask of the slots that are signed in with a profile. */
word __fastcall player_slots_signed_in_mask(void);

/* Gets a mask of the slots that have an online user. */
word __fastcall player_slots_online_mask(void);

/* Tells whether any of the four slots has an online user. */
bool __fastcall player_slots_has_online_user(void);

/* Gets the name of the slot's player, or NULL if the slot is not signed in. */
word *__fastcall player_slot_get_name(long index);

/* Gets the matchmaking playlist the slot's profile remembers as chosen last, or NONE. */
long __fastcall player_slot_get_last_playlist(long index);

/* Remembers the chosen matchmaking playlist only for a signed-in profile. */
void __fastcall player_slot_set_last_playlist(long index, long playlist_index);

/* Packs the activity, multiplayer mode, lobby privacy and elapsed minutes for friends.
   Does nothing if the slot is offline. Privacy is zero outside a party, otherwise
   session_lobby_get_privacy() plus one. Positive state_minutes take precedence over session_minutes.
   Only a change to the packed value marks it for sending. */
void __fastcall player_slot_set_presence(
	long index, long state, long multiplayer_mode, long lobby_privacy, short state_minutes, short session_minutes);

/* Remembers the campaign level chosen last, in the global preferences and in each profile that has a
   file index. Only the preferences store NONE. */
void __fastcall player_slots_set_campaign_level(long map_id);

/* Sets the saved campaign flag if the profile has a file index.
   The caller can set it before the campaign save finishes. */
void __fastcall player_slot_mark_campaign_saved(long index);

/* Returns true if the profile has a file index and its saved campaign flag is set.
   This does not establish that the save has finished. */
bool __fastcall player_slot_has_saved_campaign(long index);

/* Writes the furthest known campaign level to best_map_id and its difficulty to best_difficulty.
   Ties favor the harder difficulty. Without a profile index or a recognized level, writes NONE
   and normal difficulty. */
void __fastcall player_slot_get_furthest_level(long index, long *best_map_id, long *best_difficulty);

/* Returns the furthest campaign level among signed-in profiles with file indices, or NONE. */
long __fastcall player_slots_get_furthest_level(void);

/* Opens the screen where the player chooses a profile. If the window manager requires online play
   and the network is down, it shows a warning instead. Set online to request online sign-in after
   profile selection. This can lead to account selection or a passcode prompt. If the network has
   stopped by then, the screen closes without signing in. */
void __fastcall player_slot_open_profile_screen(long controller, bool online);

/* Loads the saved profile and opens the account picker if already logged on or if the network is running
   and no slot is signed in. Otherwise it tries to sign in locally. Local sign-in requires a successful
   profile load and a file index. */
void __fastcall player_slot_sign_in_profile(long controller, long profile_index);

/* Ends the logon, signs every slot out and leaves both network sessions. */
void __fastcall player_slots_sign_out_all(void);

/* Tells whether the slot's player may use voice. System link always allows it. Online voice requires a
   non-guest user ID with no voice restriction. */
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

/* Starts saves for changed profiles in signed-in slots. request_group is the address of the
   c_saved_game_request_group to add the requests to, or zero for separate saves. */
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
   The request pauses the campaign and its sound unless game time is already paused. */
void __fastcall controller_reconnect_dialog_update(void);

/* Gets the scenario path of the level that player_slots_get_campaign_level gives, or an empty string. */
char const *__fastcall player_slots_campaign_level_path(void);

/* Sends status changes to friends for logged-on non-guests. A session is required for the playing and
   joinable flags. Playing also requires a multiplayer mode. Voice and online status are independent. */
void __fastcall player_slot_update_friends_status(long index);

#endif
