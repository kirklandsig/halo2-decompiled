/* port: This file connects the voice engine to the headsets and speakers
   described in online_host.h under "the headset" and "the speakers".
   It runs on the host. The game's main loop makes every call.

   Start with port_voice_read_settings to see which ports have headsets.
   Follow port_voice_capture for outgoing frames. The scripted headset
   puts numbers in each frame in place of sound. The headset that records
   and plays sound is in voice_sound.c.
   Follow port_voice_play for incoming frames and their paths to the
   earpiece and speakers. */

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

/* An "ear" is what this copy hears of one talker. Ears 0 to 15 are the game's
   talkers. Ear PORT_VOICE_MAIL_EAR + the port is that port's own voice mail.
   This is the number of ears. */
#define PORT_VOICE_TALKERS (PORT_VOICE_MAIL_EAR + PORT_VOICE_PORTS)
/* a scripted frame's first byte: this marker and the port */
#define PORT_VOICE_MARKER 0xa4
#define PORT_VOICE_PORT_MASK 0x03

/* the settings */
static int port_voice_ports[PORT_VOICE_PORTS];        /* the port has a headset */
static int port_voice_sounds;                         /* the headsets are sound ones */
static int port_voice_sound_port;                     /* the port with the one microphone and earpiece */
static int port_voice_talk_always;                    /* PORT_ONLINE_HEADSET_TALK is "on" */
/* what each port says */
static int port_voice_talking[PORT_VOICE_PORTS];      /* port_voice_talk's last word */
static int port_voice_running[PORT_VOICE_PORTS];      /* scripted: the port talks and port_voice_due is set */
static unsigned int port_voice_due[PORT_VOICE_PORTS]; /* scripted: when the next frame is due */
static unsigned int port_voice_number[PORT_VOICE_PORTS]; /* scripted: the next frame's number */
static unsigned int port_voice_given[PORT_VOICE_PORTS];  /* the frames handed over */
/* what is heard of each talker */
static struct port_voice_heard port_voice_ears[PORT_VOICE_TALKERS];
static int port_voice_ears_used[PORT_VOICE_TALKERS];  /* a run has begun */
static unsigned int port_voice_ears_time[PORT_VOICE_TALKERS]; /* when the highest number of the run first came */

/* Logs once whether the headset lacks a microphone or an earpiece.
   The game assumes a complete headset and normally sends lobby and radio
   talk there, so a missing earpiece can leave the player hearing nobody. */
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
	static int said;
	const char *list = port_setting("PORT_ONLINE_HEADSET");
	const char *talk = port_setting("PORT_ONLINE_HEADSET_TALK");
	int unread = 0;
	memset(port_voice_ports, 0, sizeof(port_voice_ports));
	while (list && *list)
	{
		char *end;
		unsigned long value = strtoul(list, &end, 10);
		if (end != list && (*end == ',' || !*end) && value < PORT_VOICE_PORTS)
			port_voice_ports[value] = 1;
		else if (*list != ',')
			unread++;
		list = strchr(list, ',');
		if (list)
			list++;
	}
	/* (with none left, a headset that has sound is player one's: below) */
	port_net_report_unread(&said, "PORT_ONLINE_HEADSET", unread, "numbers from 0 to 3");
	port_voice_talk_always = talk && !strcmp(talk, "on");
	/* the one microphone and earpiece are the first port's that has a headset,
	   or the first port's of all when the list names none */
	port_voice_sounds = port_voice_sound_settings();
	port_voice_sound_port = 0;
	while (port_voice_sound_port < PORT_VOICE_PORTS && !port_voice_ports[port_voice_sound_port])
		port_voice_sound_port++;
	if (port_voice_sounds && port_voice_sound_port == PORT_VOICE_PORTS)
	{
		port_voice_sound_port = 0;
		port_voice_ports[0] = 1;
	}
	if (port_voice_sound_port < PORT_VOICE_PORTS && !port_voice_talk_always)
		port_voice_tell_missing();
}

/* Returns the check word of a scripted frame, a mix of its port and number.
   The two multipliers are the port's own and only spread the bits. The far end
   computes the same word, so both copies need the same numbers. */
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

/* Sets the port's talk button for the scripted headset and the file
   microphone. The host's own microphone ignores this switch. */
void PORT_NET_CALL port_voice_talk(int port, int on)
{
	if (port >= 0 && port < PORT_VOICE_PORTS)
		port_voice_talking[port] = on != 0;
}

/* each port's voice mask: the pitch and the whisper, less than 0 for none */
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

/* on which headsets the game has turned a talker off: a bit for each port. Voice
   mail is never off */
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

/* Returns 1 for a scripted frame with a valid marker and check word.
   It then also stores the sender's port and the frame's number. Pass NULL
   for one that is not needed, as the speakers do for both. */
static int port_voice_scripted(const unsigned char *frame, unsigned int *port, unsigned int *number)
{
	unsigned int sender = frame[0] & PORT_VOICE_PORT_MASK;
	unsigned int sequence = port_read_le32(frame + 1);
	if ((frame[0] & ~PORT_VOICE_PORT_MASK) != PORT_VOICE_MARKER ||
		port_read_le32(frame + 5) != port_voice_check(sender, sequence))
		return 0;
	if (port)
		*port = sender;
	if (number)
		*number = sequence;
	return 1;
}

/* Counts one frame in the talker's ear. With the sound headset it also plays
   the frame in the earpiece if for_earpiece is set. frame NULL means that the
   talker's next frame was lost. */
static void port_voice_hear(unsigned int talker, const unsigned char *frame, int for_earpiece)
{
	struct port_voice_heard *ear = &port_voice_ears[talker];
	unsigned int port, number;
	for (port = 0; frame && port < PORT_VOICE_PORTS; port++)
		ear->off[port] += port_voice_headset_off[talker] >> port & 1;
	if (port_voice_sounds)
	{
		if (for_earpiece)
			port_voice_sound_play(talker, frame);
		if (frame)
			ear->frames++;
		else
			ear->lost++;
		return;
	}
	if (!frame)
		return;   /* the numbers tell */
	if (!port_voice_scripted(frame, &port, &number))
	{
		ear->unknown++;
		return;
	}
	if (!port_voice_ears_used[talker])
	{
		/* a run begins with this frame */
		port_voice_ears_used[talker] = 1;
		ear->first = number;
		ear->highest_number = number;
		port_voice_ears_time[talker] = port_net_milliseconds();
	}
	else if (number > ear->highest_number)
	{
		ear->lost += number - ear->highest_number - 1;
		ear->highest_number = number;
		port_voice_ears_time[talker] = port_net_milliseconds();
	}
	else
	{
		unsigned int late = port_net_milliseconds() - port_voice_ears_time[talker];
		ear->out_of_order++;
		if (ear->highest_number - number > ear->behind)
			ear->behind = ear->highest_number - number;
		if (late > ear->late)
			ear->late = late;
	}
	ear->port = port;
	ear->frames++;
}

/* ---- the speakers (online_host.h) ----
   Each talker has a decoder of its own. Its frames of speech are decoded and
   fed to the sound device's voice source, which plays them only while the game
   has the talker on the speakers; voice mail is on from the start. Where a frame
   is missing (NULL) the decoder goes on from the last one, if there was any. */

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

static void port_voice_speak(unsigned int talker, const unsigned char *frame)
{
	short samples[PORT_VOICE_CODEC_SAMPLES];
	if (talker >= PORT_VOICE_TALKERS)
		return;
	if (frame && port_voice_scripted(frame, NULL, NULL))
		return;
	if (!frame && !port_voice_speaker_started[talker])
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
		port_voice_hear(talker, frame, port_voice_headset_on(talker, port_voice_sound_port));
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
	port_voice_hear((unsigned int)(PORT_VOICE_MAIL_EAR + port), frame, !speakers && port == port_voice_sound_port);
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
