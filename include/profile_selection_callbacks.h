/* Keeps the list of saved profiles up to date while it is shown, offers to delete a profile that cannot be
   read, and tells whether the console may sign in online by itself. */

#ifndef PROFILE_SELECTION_CALLBACKS_H
#define PROFILE_SELECTION_CALLBACKS_H

/* Deletes the profile that could not be read, once the player has agreed to it. */
bool __stdcall dialog_callback_delete_unreadable_profile(long);

/* Tells whether an automatic sign-in may still be tried: the network is up, the console's setting allows
   it and no attempt has been made. */
bool __fastcall online_can_sign_in_automatically();

extern long g_saved_game_request_count;
extern bool g_online_auto_signin_attempted;

#endif
