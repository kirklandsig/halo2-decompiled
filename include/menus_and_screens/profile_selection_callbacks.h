/* What the list of profiles (profile_select_screen.h) shares with the saving of files and with online sign-in:
   the count of outstanding saved game requests, the deletion of a profile that the game could not read
   and the check for automatic online sign-in. */

#ifndef PROFILE_SELECTION_CALLBACKS_H
#define PROFILE_SELECTION_CALLBACKS_H

/* How many saved game requests are outstanding. The profile list refreshes its cache only at zero. */
extern long g_saved_game_request_count;

/* All controllers share one automatic online sign-in attempt. When sign-in is allowed,
   online_find_automatic_signin_user sets this flag and uses up the attempt even if the chosen
   profile has no gamertag or no matching account is found. */
extern bool g_online_auto_signin_attempted;

/* After confirmation, tries to delete the unreadable profile at g_profile_pending_delete_index.
   Adjusts the player slots' file indices and clears the pending index even if deletion fails.
   Always returns true to close the dialog. */
bool __stdcall dialog_callback_delete_unreadable_profile(long unused);

/* Tells whether an automatic sign-in may still be tried. True before the first attempt if the network is
   running and the console's setting allows it. */
bool __fastcall online_can_sign_in_automatically();

#endif
