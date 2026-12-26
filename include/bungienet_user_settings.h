/* The settings that online storage keeps for a signed-in user, in the file bungienet_user.dat. */

#ifndef BUNGIENET_USER_SETTINGS_H
#define BUNGIENET_USER_SETTINGS_H

/* Checks signed-in controllers in order. Guests get the default level. Only one download can run,
   so users with an unknown access level must wait for an idle request. */
void __fastcall bungienet_user_settings_request_all(void);

#endif
