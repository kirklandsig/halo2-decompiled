// @flags /O2 /arch:SSE /Gr /GL-
/* Tells whether a controller port is playing or recording voice mail. It is a file of its own, with its own
   build flags and the standard calling convention, to match the original's code. */

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include <xhv.h>
#include "network_voice.h"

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
