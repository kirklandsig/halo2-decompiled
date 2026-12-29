/* Headset counts shared by the native, system link and full house tests. */
#ifndef PORT_ONLINE_VOICE_HEARD_TEST_H
#define PORT_ONLINE_VOICE_HEARD_TEST_H

#include "online_host.h"

/* A missing or unknown talker has no frames. Voice mail uses the same
   counters as players, starting at PORT_VOICE_MAIL_EAR. */
static port_voice_heard voice_heard_now(long talker)
{
	port_voice_heard heard = {};
	if (talker >= 0)
		port_voice_heard_from((unsigned int)talker, &heard);
	return heard;
}

#endif
