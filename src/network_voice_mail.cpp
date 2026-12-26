// @flags /O2 /arch:SSE /Gr /GL-
/* Tells the voice message recording screen whether a controller port is playing or recording voice mail.
   Both operations share one busy flag. */

#include "network_voice.h"
#include "network_voice_mail.h"

static inline bool voice_available(void)
{
	return g_voice_globals.initialized && g_voice_xhv.initialized;
}

// @retail 0x53970
bool __stdcall voice_mail_is_active(long port)
{
	bool result = false;
	if (voice_available())
		result = g_voice_xhv.voice_mail_active[port];
	return result;
}
