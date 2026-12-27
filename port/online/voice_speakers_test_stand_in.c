/* port: This host code stands in for the sound device's voice source
   (port/sound/voice_source.h) in tests that link this folder's host side
   without the sound device. It records what voice_headset.c asks of the
   speakers so online_native_test.cpp can check the last route, each
   talker's on or off setting and the sample counts.
   It stores no audio and plays nothing. It counts all samples fed to
   each talker while on. sound_voice_held reports at most one second
   of that count, the amount the voice source can hold. */

#ifdef PORT_ONLINE_NATIVE

#include "online_host.h"
#include "../platform/game_address.h"
#include "../sound/voice_source.h"

/* what the native test reads (online_native_test.cpp has the same
   layout: four bytes for each number and address in both ABIs) */
struct port_test_speakers
{
	unsigned int routes;             /* sound_voice_route calls */
	unsigned int route_talker;       /* the last one's talker */
	PORT_ADDRESS(const void *) route_bins;          /* and its bins */
	unsigned int enables;            /* sound_voice_enable calls */
	int on[sound_voice_talkers];     /* each talker on (1) or off (0) */
	unsigned int fed[sound_voice_talkers];    /* samples fed to each talker while on */
	unsigned int feeds;              /* sound_voice_feed calls */
	unsigned int last_count;         /* the last feed's samples */
};

static const struct port_test_speakers port_test_speakers_initial = {
	.on = {[sound_voice_mail] = 1, [sound_voice_mail + 1] = 1, [sound_voice_mail + 2] = 1, [sound_voice_mail + 3] = 1}
};
static struct port_test_speakers port_test_speakers_seen = port_test_speakers_initial;

/* Clear the recorded calls and sample counts and restore the initial settings.
   Only the voice mail talkers start on, as they do in the voice source. */
void PORT_NET_CALL port_test_speakers_reset(void)
{
	port_test_speakers_seen = port_test_speakers_initial;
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
	return held ? (int)(held / (sound_voice_rate / 1000)) : -1;
}

#endif /* PORT_ONLINE_NATIVE */
