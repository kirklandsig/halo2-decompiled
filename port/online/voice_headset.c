/* port: the headsets and the speakers that the voice engine talks and
   listens through (online_host.h, "the headset" and "the speakers"): which
   ports have a headset, the scripted headset, whose frames carry numbers in
   place of sound, and the talkers' way to the speakers. The headset with sound
   is voice_sound.c. Host code. Built only with PORT_ONLINE_NATIVE. */

#ifdef PORT_ONLINE_NATIVE

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../runtime/host_settings.h"
#include "online_bytes.h"
#include "online_host.h"
#include "online_host_system.h"
#include "voice_codec.h"
#include "voice_sound.h"
#include "../sound/voice_source.h"
#include "../platform/game_address.h"

/* ---- the headset ---- */

/* the game's talkers 0 to 15, then the ears of the ports' voice mail */
#define PORT_VOICE_TALKERS (PORT_VOICE_MAIL_EAR + PORT_VOICE_PORTS)
/* a scripted frame's first byte: this marker and the port */
#define PORT_VOICE_MARKER 0xa4

static int port_voice_ports[PORT_VOICE_PORTS];        /* the port has a headset */
static int port_voice_sounds;                         /* the headsets are sound ones */
static int port_voice_sound_port;                     /* and this port has the microphone */
static int port_voice_talk_always;                    /* PORT_ONLINE_HEADSET_TALK is "on" */
static int port_voice_talking[PORT_VOICE_PORTS];      /* port_voice_talk's last word */
static int port_voice_running[PORT_VOICE_PORTS];      /* frames are being counted */
static unsigned int port_voice_due[PORT_VOICE_PORTS]; /* when the next frame is due */
static unsigned int port_voice_number[PORT_VOICE_PORTS];
static unsigned int port_voice_given[PORT_VOICE_PORTS];
static struct port_voice_heard port_voice_ears[PORT_VOICE_TALKERS];
static int port_voice_ears_used[PORT_VOICE_TALKERS];
static unsigned int port_voice_ears_time[PORT_VOICE_TALKERS]; /* when the last number came */

/* The game takes a headset for a whole one and gives it the talk that the
   speakers have without it. So one that lacks an end is told of, once, for
   the player who looks in the log for why nobody is heard */
static void port_voice_tell_missing(void)
{
	static int told;
	if (told)
		return;
	told = 1;
	if (!port_setting("PORT_ONLINE_HEADSET_MICROPHONE"))
		fputs("voice: the headset has no microphone, so nobody hears its player. Set PORT_ONLINE_HEADSET_MICROPHONE to host, "
			"for the PC's own\n", stderr);
	if (!port_setting("PORT_ONLINE_HEADSET_EARPIECE"))
		fputs("voice: the headset has no earpiece, so its player hears nobody in the lobby and by radio. Set "
			"PORT_ONLINE_HEADSET_EARPIECE to host, for the PC's own sound\n", stderr);
}

void port_voice_read_settings(void)
{
	const char *list = port_setting("PORT_ONLINE_HEADSET");
	const char *talk = port_setting("PORT_ONLINE_HEADSET_TALK");
	memset(port_voice_ports, 0, sizeof(port_voice_ports));
	while (list && *list)
	{
		char *end;
		unsigned long value = strtoul(list, &end, 10);
		if (end != list && (*end == ',' || !*end) && value < PORT_VOICE_PORTS)
			port_voice_ports[value] = 1;
		list = strchr(list, ',');
		if (list)
			list++;
	}
	port_voice_talk_always = talk && !strcmp(talk, "on");
	/* one microphone: the first port's that has a headset, the first port
	   of all when the list names none */
	port_voice_sounds = port_voice_sound_settings();
	for (port_voice_sound_port = 0; port_voice_sound_port < PORT_VOICE_PORTS && !port_voice_ports[port_voice_sound_port];)
		port_voice_sound_port++;
	if (port_voice_sounds && port_voice_sound_port == PORT_VOICE_PORTS)
	{
		port_voice_sound_port = 0;
		port_voice_ports[0] = 1;
	}
	if (port_voice_sound_port < PORT_VOICE_PORTS && !port_voice_talk_always)
		port_voice_tell_missing();
}

/* the check word of a scripted frame: a mix of its port and number */
static unsigned int port_voice_check(unsigned int port, unsigned int number)
{
	unsigned int value = (number + 1) * 2654435761u ^ (port + 1) * 40503u;
	return value ^ value >> 15;
}

int PORT_NET_CALL port_voice_headset(int port)
{
	port_net_know_settings();
	return port >= 0 && port < PORT_VOICE_PORTS && port_voice_ports[port];
}

void PORT_NET_CALL port_voice_talk(int port, int on)
{
	if (port >= 0 && port < PORT_VOICE_PORTS)
		port_voice_talking[port] = on != 0;
}

static float port_voice_masks[PORT_VOICE_PORTS][2] = { { -1.0f, -1.0f }, { -1.0f, -1.0f }, { -1.0f, -1.0f }, { -1.0f, -1.0f } };

void PORT_NET_CALL port_voice_mask(int port, float pitch, float whisper)
{
	if (port >= 0 && port < PORT_VOICE_PORTS)
	{
		port_voice_masks[port][0] = pitch;
		port_voice_masks[port][1] = whisper;
	}
}

int PORT_NET_CALL port_voice_capture(int port, unsigned char *frame)
{
	unsigned int now, behind;
	if (!port_voice_headset(port))
		return 0;
	if (port_voice_sounds)
	{
		if (port != port_voice_sound_port ||
			!port_voice_sound_capture(port_voice_talk_always || port_voice_talking[port], port_voice_masks[port], frame))
			return 0;
		port_voice_given[port]++;
		return 1;
	}
	if (!port_voice_talk_always && !port_voice_talking[port])
	{
		port_voice_running[port] = 0;
		return 0;
	}
	now = port_net_milliseconds();
	if (!port_voice_running[port])
	{
		/* the talk begins: the first frame is due one interval from now */
		port_voice_running[port] = 1;
		port_voice_due[port] = now + PORT_VOICE_FRAME_MILLISECONDS;
		return 0;
	}
	behind = now - port_voice_due[port];
	if ((int)behind < 0)
		return 0;
	if (behind > PORT_VOICE_BACKLOG * PORT_VOICE_FRAME_MILLISECONDS)
	{
		/* nobody asked in time: the frames too old to matter are gone, as a
		   microphone's buffer would have run over; their numbers are spent */
		unsigned int dropped = behind / PORT_VOICE_FRAME_MILLISECONDS - PORT_VOICE_BACKLOG;
		port_voice_number[port] += dropped;
		port_voice_due[port] += dropped * PORT_VOICE_FRAME_MILLISECONDS;
	}
	/* PORT_VOICE_HEADSET_SIZE bytes: the marker with the port, the number,
	   the check word */
	frame[0] = (unsigned char)(PORT_VOICE_MARKER | port);
	port_write_le32(frame + 1, port_voice_number[port]);
	port_write_le32(frame + 5, port_voice_check((unsigned int)port, port_voice_number[port]));
	port_voice_number[port]++;
	port_voice_given[port]++;
	port_voice_due[port] += PORT_VOICE_FRAME_MILLISECONDS;
	return 1;
}

unsigned int PORT_NET_CALL port_voice_captured(int port)
{
	return port >= 0 && port < PORT_VOICE_PORTS ? port_voice_given[port] : 0;
}

/* the headsets the game has a talker off (online_host.h), a bit for each port;
   a port's own voice mail is never off */
static unsigned char port_voice_headset_off[PORT_VOICE_TALKERS];

void PORT_NET_CALL port_voice_headset_enable(unsigned int talker, int port, int on)
{
	if (talker >= PORT_VOICE_MAIL_EAR || port < 0 || port >= PORT_VOICE_PORTS)
		return;
	if (on)
		port_voice_headset_off[talker] &= (unsigned char)~(1 << port);
	else
		port_voice_headset_off[talker] |= (unsigned char)(1 << port);
}

int PORT_NET_CALL port_voice_headset_on(unsigned int talker, int port)
{
	return talker < PORT_VOICE_TALKERS && port >= 0 && port < PORT_VOICE_PORTS && !(port_voice_headset_off[talker] >> port & 1);
}

void PORT_NET_CALL port_voice_headset_anew(unsigned int talker)
{
	if (talker < PORT_VOICE_MAIL_EAR)
		port_voice_headset_off[talker] = 0;
}

/* a frame heard: counted on the talker's ear */
static void port_voice_hear(unsigned int talker, const unsigned char *frame)
{
	struct port_voice_heard *ear = &port_voice_ears[talker];
	unsigned int port, number;
	for (port = 0; frame && port < PORT_VOICE_PORTS; port++)
		ear->off[port] += port_voice_headset_off[talker] >> port & 1;
	if (port_voice_sounds)
	{
		if (port_voice_headset_on(talker, port_voice_sound_port))
			port_voice_sound_play(talker, frame);
		if (frame)
			ear->frames++;
		else
			ear->lost++;
		return;
	}
	if (!frame)
		return;   /* the numbers tell */
	port = frame[0] & 3;
	number = port_read_le32(frame + 1);
	if ((frame[0] & ~3) != PORT_VOICE_MARKER || port_read_le32(frame + 5) != port_voice_check(port, number))
	{
		ear->unknown++;
		return;
	}
	if (!port_voice_ears_used[talker])
	{
		/* a run begins with this frame */
		port_voice_ears_used[talker] = 1;
		ear->first = number;
		ear->last = number;
		port_voice_ears_time[talker] = port_net_milliseconds();
	}
	else if (number > ear->last)
	{
		ear->lost += number - ear->last - 1;
		ear->last = number;
		port_voice_ears_time[talker] = port_net_milliseconds();
	}
	else
	{
		unsigned int late = port_net_milliseconds() - port_voice_ears_time[talker];
		ear->out_of_order++;
		if (ear->last - number > ear->behind)
			ear->behind = ear->last - number;
		if (late > ear->late)
			ear->late = late;
	}
	ear->port = port;
	ear->frames++;
}

/* ---- the speakers (online_host.h) ----
   Each talker's frames that carry speech are decoded with a decoder of
   the talker's own and fed to the sound device's voice source, which
   plays them only while the game has the talker on (port 4's priority; a
   voice mail talker is on from the start). A frame the engine gave up
   (NULL) is filled in by the decoder, as the headset fills it, once the
   talker has spoken. Every frame goes, whether a headset takes it too or
   not: the game decides by the priorities which of them plays. */
static struct port_voice_decoder port_voice_speaker_decoders[PORT_VOICE_TALKERS];
static unsigned char port_voice_speaker_started[PORT_VOICE_TALKERS];
static unsigned int port_voice_speaker_frames[PORT_VOICE_TALKERS];
static unsigned char port_voice_speaker_on[PORT_VOICE_MAIL_EAR];
/* the game's mix bin list (DSMIXBINS in the platform layer's sound
   header, 8 bytes on both builds): a count and a pointer to
   that many pairs of a bin and a volume */
struct port_voice_bin_pair
{
	uint32_t bin;
	int32_t volume;
};
struct port_voice_bin_list
{
	uint32_t count;
	PORT_ADDRESS(const struct port_voice_bin_pair *) pairs;
};
static struct
{
	unsigned int count;
	struct port_voice_bin_pair pairs[PORT_VOICE_SPEAKER_BINS];
} port_voice_speaker_bins[PORT_VOICE_MAIL_EAR];

/* a frame of the scripted headset: its marker and a good check word */
static int port_voice_scripted(const unsigned char *frame)
{
	unsigned int port = frame[0] & 3, number = port_read_le32(frame + 1);
	return (frame[0] & ~3) == PORT_VOICE_MARKER && port_read_le32(frame + 5) == port_voice_check(port, number);
}

static void port_voice_speak(unsigned int talker, const unsigned char *frame)
{
	short samples[PORT_VOICE_CODEC_SAMPLES];
	if (talker >= PORT_VOICE_TALKERS)
		return;
	if (frame ? port_voice_scripted(frame) : !port_voice_speaker_started[talker])
		return;
	if (!port_voice_speaker_started[talker])
	{
		port_voice_speaker_started[talker] = 1;
		port_voice_decoder_start(&port_voice_speaker_decoders[talker]);
	}
	port_voice_decode(&port_voice_speaker_decoders[talker], frame, samples);
	sound_voice_feed(talker, (const int16_t *)samples, PORT_VOICE_CODEC_SAMPLES);
	port_voice_speaker_frames[talker]++;
}

void PORT_NET_CALL port_voice_speakers_route(unsigned int talker, const void *bins)
{
	if (talker < PORT_VOICE_MAIL_EAR)
	{
		const struct port_voice_bin_list *list = (const struct port_voice_bin_list *)bins;
		unsigned int i;
		port_voice_speaker_bins[talker].count = list && list->pairs ? list->count : 0;
		for (i = 0; i < port_voice_speaker_bins[talker].count && i < PORT_VOICE_SPEAKER_BINS; i++)
			port_voice_speaker_bins[talker].pairs[i] = PORT_LOAD(const struct port_voice_bin_pair *, list->pairs)[i];
		sound_voice_route(talker, (const struct port_dsmixbins *)bins);
	}
}

void PORT_NET_CALL port_voice_speakers_enable(unsigned int talker, int on)
{
	if (talker < PORT_VOICE_MAIL_EAR)
	{
		port_voice_speaker_on[talker] = on != 0;
		sound_voice_enable(talker, on);
	}
}

unsigned int PORT_NET_CALL port_voice_speakers_fed(unsigned int talker)
{
	return talker < PORT_VOICE_TALKERS ? port_voice_speaker_frames[talker] : 0;
}

int PORT_NET_CALL port_voice_speakers_on(unsigned int talker)
{
	if (talker < PORT_VOICE_MAIL_EAR)
		return port_voice_speaker_on[talker];
	return talker < PORT_VOICE_TALKERS;
}

unsigned int PORT_NET_CALL port_voice_speakers_held(unsigned int talker)
{
	return talker < PORT_VOICE_TALKERS ? sound_voice_held(talker) : 0;
}

unsigned int PORT_NET_CALL port_voice_speakers_bins(unsigned int talker, unsigned int *bins, int *volumes)
{
	unsigned int i, count;
	if (talker >= PORT_VOICE_MAIL_EAR)
		return 0;
	count = port_voice_speaker_bins[talker].count;
	for (i = 0; i < count && i < PORT_VOICE_SPEAKER_BINS; i++)
	{
		if (bins)
			bins[i] = port_voice_speaker_bins[talker].pairs[i].bin;
		if (volumes)
			volumes[i] = port_voice_speaker_bins[talker].pairs[i].volume;
	}
	return count;
}

void PORT_NET_CALL port_voice_play(unsigned int talker, const unsigned char *frame)
{
	if (talker < PORT_VOICE_MAIL_EAR)
	{
		port_voice_hear(talker, frame);
		port_voice_speak(talker, frame);
	}
}

int PORT_NET_CALL port_voice_left(unsigned int talker)
{
	int left = -1, speakers = -1;
	if (talker >= PORT_VOICE_MAIL_EAR)
		return -1;
	if (port_voice_sounds && port_voice_headset_on(talker, port_voice_sound_port))
		left = port_voice_sound_left(talker);
	/* on the speakers, alone or as well: whichever runs out first */
	if (port_voice_speaker_on[talker])
		speakers = sound_voice_left(talker);
	return speakers >= 0 && (left < 0 || speakers < left) ? speakers : left;
}

void PORT_NET_CALL port_voice_play_mail(int port, int speakers, const unsigned char *frame)
{
	if (port < 0 || port >= PORT_VOICE_PORTS)
		return;
	if (speakers)
	{
		port_voice_ears[PORT_VOICE_MAIL_EAR + port].speakers++;
		port_voice_speak((unsigned int)(PORT_VOICE_MAIL_EAR + port), frame);
	}
	port_voice_hear((unsigned int)(PORT_VOICE_MAIL_EAR + port), frame);
}

void PORT_NET_CALL port_voice_heard_anew(unsigned int talker)
{
	if (talker < PORT_VOICE_TALKERS)
		port_voice_ears_used[talker] = 0;
}

int PORT_NET_CALL port_voice_heard_from(unsigned int talker, struct port_voice_heard *heard)
{
	if (talker >= PORT_VOICE_TALKERS)
		return -1;
	*heard = port_voice_ears[talker];
	return 0;
}

#else

/* an empty file is not valid C */
typedef int port_voice_headset_offline;

#endif
