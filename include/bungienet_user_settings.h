/* The settings that online storage keeps for a signed-in user, in the file bungienet_user.dat. */

#ifndef BUNGIENET_USER_SETTINGS_H
#define BUNGIENET_USER_SETTINGS_H

/* Checks signed-in controllers in order. Guests get the default access level even during a download.
   Starts one download for a user with an unknown level. Other such users need another call. */
void __fastcall bungienet_user_settings_request_all(void);

#endif
