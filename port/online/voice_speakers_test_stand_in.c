/* port/online/voice_speakers_test_stand_in.c: the tests' stand-in for the
   sound device's voice source (port/sound/voice_source.h), for the
   programs that link port/online's host side without the sound device
   (build_test.py's two tests). It records what the host side asks of the
   speakers (voice_headset.c) for the native test to check: the
   last route, each talker's on or off, and the samples fed to each. It
   has no mixer, so it plays nothing: a talker holds what it was fed while
   on, at most a second's worth as the voice source keeps.
   Host code; the name keeps it out of port/link.py's game image, which
   links the sound device itself. Empty without PORT_ONLINE_NATIVE. */

#ifdef PORT_ONLINE_NATIVE

#include <string.h>

#include "online_host.h"
#include "../platform/game_address.h"
#include "../sound/voice_source.h"

/* what the native test reads (online_native_test.cpp has the same
   layout: every field four bytes in both ABIs) */
struct port_test_speakers
{
	unsigned int routes;             /* sound_voice_route calls */
	unsigned int route_talker;       /* the last one's talker */
	PORT_ADDRESS(const void *) route_bins;          /* and its bins */
	unsigned int enables;            /* sound_voice_enable calls */
	int on[sound_voice_talkers];     /* each talker on (1) or off (0) */
	unsigned int fed[sound_voice_talkers];    /* samples fed to each talker */
	unsigned int feeds;              /* sound_voice_feed calls */
	unsigned int last_count;         /* the last feed's samples */
};

static struct port_test_speakers port_test_speakers_seen = {
	.on = {[sound_voice_mail] = 1, [sound_voice_mail + 1] = 1, [sound_voice_mail + 2] = 1, [sound_voice_mail + 3] = 1}
};

/* the voice mail talkers start on, as the voice source's do */
void PORT_NET_CALL port_test_speakers_reset(void)
{
	int i;
	memset(&port_test_speakers_seen, 0, sizeof(port_test_speakers_seen));
	for (i = sound_voice_mail; i < sound_voice_talkers; i++)
		port_test_speakers_seen.on[i] = 1;
}

const struct port_test_speakers *PORT_NET_CALL port_test_speakers_get(void)
{
	return &port_test_speakers_seen;
}

void SOUND_VOICE_CALL sound_voice_route(unsigned talker, const struct port_dsmixbins *bins)
{
	port_test_speakers_seen.routes++;
	port_test_speakers_seen.route_talker = talker;
	port_test_speakers_seen.route_bins = PORT_STORE(bins);
}

void SOUND_VOICE_CALL sound_voice_enable(unsigned talker, int on)
{
	port_test_speakers_seen.enables++;
	if (talker < sound_voice_talkers)
		port_test_speakers_seen.on[talker] = on != 0;
}

void SOUND_VOICE_CALL sound_voice_feed(unsigned talker, const int16_t *samples, unsigned count)
{
	if (talker >= sound_voice_talkers || !samples || !count)
		return;
	port_test_speakers_seen.feeds++;
	port_test_speakers_seen.last_count = count;
	if (port_test_speakers_seen.on[talker])
		port_test_speakers_seen.fed[talker] += count;
}

unsigned SOUND_VOICE_CALL sound_voice_held(unsigned talker)
{
	if (talker >= sound_voice_talkers)
		return 0;
	return port_test_speakers_seen.fed[talker] < sound_voice_rate ? port_test_speakers_seen.fed[talker] : sound_voice_rate;
}

int SOUND_VOICE_CALL sound_voice_left(unsigned talker)
{
	unsigned held = sound_voice_held(talker);
	return held ? (int)(held / 8) : -1;
}

#endif /* PORT_ONLINE_NATIVE */
