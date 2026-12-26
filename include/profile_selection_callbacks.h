/* Deleting a profile the game could not read and checking whether automatic online sign-in is available. */

#ifndef PROFILE_SELECTION_CALLBACKS_H
#define PROFILE_SELECTION_CALLBACKS_H

/* The profile list waits for outstanding saved game requests before refreshing its cache. */
extern long g_saved_game_request_count;

/* All controllers share one attempt. Once allowed, online_find_automatic_signin_user uses it
   even if the profile has no gamertag or no matching account is found. */
extern bool g_online_auto_signin_attempted;

/* On confirmation, tries to delete the pending file and adjusts the slots' file indices.
   Clears the pending index and returns true even if deletion fails. */
bool __stdcall dialog_callback_delete_unreadable_profile(long unused);

/* True before the first attempt if the network is running and the console allows automatic sign-in. */
bool __fastcall online_can_sign_in_automatically();

#endif
