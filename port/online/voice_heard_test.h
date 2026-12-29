/* Headset counts shared by the native, system link and full house tests. */
#ifndef PORT_ONLINE_VOICE_HEARD_TEST_H
#define PORT_ONLINE_VOICE_HEARD_TEST_H

#include "online_host.h"

/* Return the stored headset counters for this talker index, or zeros for
   a negative or out-of-range index. Unregistering a talker leaves the
   counters intact. Voice mail indices start at PORT_VOICE_MAIL_EAR. */
static port_voice_heard voice_heard_now(long talker)
{
	port_voice_heard heard = {};
	if (talker >= 0)
		port_voice_heard_from((unsigned int)talker, &heard);
	return heard;
}

#endif
