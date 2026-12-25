/* Each controller has one of four local player slots in g_player_slots. */

#ifndef PLAYER_SLOT_STATE_H
#define PLAYER_SLOT_STATE_H

#include "base_definitions.h"

struct s_profile_record;

/* Either output may be NULL. */
void __fastcall player_slot_get_session_record(long index, dword *xuid, s_profile_record *record);

/* Sends the slot's record and voice flags only if it has a session user. */
void __fastcall player_slot_send_session_record(long index);

/* Releases the profile's file index and clears the signed-in flag without removing the session user. */
void __fastcall player_slot_clear_profile(long index);

/* Online slots use the gamertag, numbered for guests. Other slots use the signed-in profile's name or an
   empty string. The session receives the updated record. */
void __fastcall player_slot_update_name(long index);

/* Marks whether the slot has an online user, and renames the slot when it no longer has one. */
void __fastcall player_slot_set_online(long index, bool active);

/* Stores up to 15 bytes of the gamertag for a signed-in, non-default profile with a file index. */
void __fastcall player_slot_remember_gamertag(long index, char const *name);

bool __fastcall player_slot_is_guest(long index);

/* Counts the slots with an online user that is not a guest. */
short __fastcall player_slots_count_online_accounts(void);

/* Counts the other slots whose online user belongs to this slot's account. It is 0 when this slot is
   itself a guest. */
short __fastcall player_slot_count_guests(long controller);

/* For an account holder, signs out every other online slot with the same user ID. */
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

/* Remembers the chosen matchmaking playlist in the slot's profile. */
void __fastcall player_slot_set_last_playlist(long index, long value);

/* Builds what friends are told the slot's player is doing, and marks it to be sent if it changed.
   unknown08 is the multiplayer mode and unknown04 the lobby privacy of s_online_presence_source, which
   lists the states. */
void __fastcall player_slot_set_presence(
	long index, long state, long unknown08, long unknown04, short minutes_a, short minutes_b);

/* The global preference stores even NONE. Only indexed profiles receive a non-NONE level. */
void __fastcall player_slots_set_campaign_level(long value);

/* Notes in the slot's profile that it holds a saved campaign game. */
void __fastcall player_slot_mark_campaign_saved(long index);

/* Tells whether the slot's profile holds a saved campaign game. */
bool __fastcall player_slot_has_saved_campaign(long index);

/* Returns the furthest known campaign level in best_key and its difficulty in best_index. Without a
   profile index or a recognized level the results are NONE and 1. */
void __fastcall player_slot_get_furthest_level(long index, long *best_key, long *best_index);

/* Returns the furthest campaign level among signed-in profiles with file indices, or NONE. */
long __fastcall player_slots_get_furthest_level(void);

/* Opens the screen where the player chooses a profile, or a dialog when online play is required and the
   network is not running. With flag set, the chosen profile is signed in online too. */
void __fastcall player_slot_open_profile_screen(long controller, bool flag);

/* Loads the saved profile and opens the account picker if already logged on or if the network is running
   and no slot is signed in. Otherwise the slot signs in locally. */
void __fastcall player_slot_sign_in_profile(long controller, long profile_index);

/* Ends the logon, signs every slot out and leaves both network sessions. */
void __fastcall player_slots_sign_out_all(void);

/* System link always allows voice. Online voice requires a non-guest user ID with no voice restriction. */
bool __fastcall player_slot_can_use_voice(long index);

/* Cancels both lookups and clears the clan record. Only online account holders start a new lookup, whose
   results player_slots_update collects. */
void __fastcall player_slot_refresh_clan(long index);

/* The first new button press ends the scan. */
void __fastcall controllers_update_menu_input(dword time);

/* Closes the online tasks that look up the slot's clan and its members. */
void __fastcall player_slot_dispose_online_tasks(long index);

/* Clears the slot's online user, clan and presence, and goes back to the profile's name. */
void __fastcall player_slot_clear_online_user(long index);

/* Signs the slot out: clears its online user, session user, profile and name. */
void __fastcall player_slot_sign_out(long index);

/* Saves the profile of every signed in slot that changed during the game. */
void __fastcall player_slots_save_changed_profiles(void);

/* Starts saves for changed profiles in signed-in slots. The value points to the c_saved_game_request_group
   that supplies the requests, or is zero for standalone saves. */
void __fastcall player_slots_start_saving_profiles(long value);

/* Applies the profile's gamepad settings. Button layouts 1 through 3 each change two entries in the
   default map. */
void __fastcall player_slot_apply_gamepad_settings(long index);

/* Gets the index of the window that belongs to a controller, or 4 for the one all share. */
long __fastcall controller_get_window_index(long controller);

/* Gets the campaign level chosen last, from the first signed in slot or the global preferences, or 1 when
   neither has one. */
long __fastcall player_slots_get_campaign_level(void);

/* Notes that an unplugged controller must be plugged in again, if its slot is signed in or a window needs
   it. */
void __fastcall controller_flag_for_reconnect(long index);

/* Only the first required missing controller can open a reconnect dialog. Opening it pauses the campaign
   and its sound if game time is running. */
void __fastcall controller_reconnect_dialog_update(void);

/* Gets the scenario path of the campaign level chosen last, or an empty string. */
char const *__fastcall player_slots_campaign_level_path(void);

/* Sends status changes to friends for logged-on non-guests. A session is required for the playing and
   joinable flags. The online and voice flags are independent of the session. */
void __fastcall player_slot_update_friends_status(long index);

#endif
