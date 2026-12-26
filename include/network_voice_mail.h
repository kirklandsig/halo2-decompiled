/* Tells whether a controller port is playing or recording voice mail. */

#ifndef NETWORK_VOICE_MAIL_H
#define NETWORK_VOICE_MAIL_H

/* Use controller ports 0 through 3. Return false when voice is unavailable. */
bool __stdcall voice_mail_is_active(long port);

#endif
