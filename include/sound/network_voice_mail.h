/* Tells whether a controller port is playing or recording voice mail. */

#ifndef NETWORK_VOICE_MAIL_H
#define NETWORK_VOICE_MAIL_H

/* Returns true while the port plays or records voice mail. The ports are 0 through 3. Returns false when voice
   is unavailable. */
bool __stdcall voice_mail_is_active(long port);

#endif
