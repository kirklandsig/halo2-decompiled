/* The record of what voice_headset.c asked of the speakers, for the native
   voice tests. voice_speakers_test_stand_in.c, host code, fills it in place of
   the sound device. online_native_test_voice.h, built as a game file is, reads
   it. Both sides use the game's four-byte address for the mix bins. */
#ifndef PORT_ONLINE_VOICE_SPEAKERS_TEST_H
#define PORT_ONLINE_VOICE_SPEAKERS_TEST_H

#include "online_host.h"
#include "../platform/game_address.h"
#include "../sound/voice_source.h"

struct port_test_speakers
{
	unsigned int routes;                    /* sound_voice_route calls */
	unsigned int route_talker;              /* the last one's talker */
	PORT_ADDRESS(const void *) route_bins;  /* and its bins */
	unsigned int enables;                   /* sound_voice_enable calls */
	int on[sound_voice_talkers];            /* each talker on (1) or off (0) */
	unsigned int fed[sound_voice_talkers];  /* samples fed to each talker while on */
	unsigned int feeds;                     /* sound_voice_feed calls with a real talker and samples, on or off */
	unsigned int last_count;                /* the last feed's samples */
};

#ifdef __cplusplus
extern "C" {
#endif

void PORT_NET_CALL port_test_speakers_reset(void);
/* Returns the record itself, not a copy. It stays valid and shows every later call. */
const struct port_test_speakers *PORT_NET_CALL port_test_speakers_get(void);

#ifdef __cplusplus
}
#endif

#endif
