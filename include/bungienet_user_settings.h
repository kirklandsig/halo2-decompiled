/* The settings that online storage keeps for a signed-in user, in the file bungienet_user.dat. */

#ifndef BUNGIENET_USER_SETTINGS_H
#define BUNGIENET_USER_SETTINGS_H

/* Requests the settings of signed-in users whose access level is unknown. All controllers share one request, so only
   the first such user gets a download, and only while the request is idle. The others need another call.
   Guests get the default access level even during a download. */
void __fastcall bungienet_user_settings_request_all(void);

#endif
