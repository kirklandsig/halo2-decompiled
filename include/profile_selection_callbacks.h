/* Deleting a profile the game could not read and checking whether automatic online sign-in is available. */

#ifndef PROFILE_SELECTION_CALLBACKS_H
#define PROFILE_SELECTION_CALLBACKS_H

/* The profile list waits for outstanding saved game requests before refreshing its cache. */
extern long g_saved_game_request_count;

/* online_find_automatic_signin_user sets this on the first attempt. */
extern bool g_online_auto_signin_attempted;

/* Deletes the pending file on confirmation, refreshes file indices and always returns true. */
bool __stdcall dialog_callback_delete_unreadable_profile(long unused);

/* True before the first attempt if the network is running and the console allows automatic sign-in. */
bool __fastcall online_can_sign_in_automatically();

#endif
