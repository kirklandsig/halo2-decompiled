/* The settings that online storage keeps for a signed-in user, in the file bungienet_user.dat. */

#ifndef BUNGIENET_USER_SETTINGS_H
#define BUNGIENET_USER_SETTINGS_H

/* Requests the settings of each signed-in user who has no voice setting yet. A guest gets the default.
   There is one request for all, so while it runs other users get none. */
void __fastcall bungienet_user_settings_request_all(void);

#endif
