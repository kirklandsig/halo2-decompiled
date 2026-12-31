/* port: This file gives the voice engine a microphone and an earpiece
   (voice_sound.h). Each uses either the host's own sound or a sound file.
   This host code uses the C library and POSIX threads. On Windows the
   runtime's host layer supplies them (port/runtime/windows).

   Start with port_voice_sound_settings to see how the headset starts.
   Follow port_voice_sound_capture for outgoing frames and
   port_voice_sound_play for incoming frames. The sound processing is
   in microphone_block and earpiece_block.

   - The microphone gives blocks of 20 ms at 8,000 samples a second. It detects
     speech by its peaks in a quiet room and by its level above the noise
     elsewhere. Silent blocks leave the room estimate alone.
     To keep whole words, it sends up to two blocks before speech and continues
     briefly after it. voice_codec.c packs a block into the nine bytes of a frame.
   - The earpiece mixes the frames that voice_headset.c sends to this headset.
     Disabling a talker leaves queued sound playing.
     Each talker has a decoder and a queue of its own. The default rate for
     voice alone is 12 packets a second. Other traffic can change the rate.
     A talker's frames can come several at a time. The lead
     helps keep sound playing until the next batch arrives. Playback starts
     when the queue holds a lead of 6 to 20 blocks or the first block
     has waited that long. The lead grows if the queue runs dry in the middle
     of a word and shrinks if it runs dry in a pause. When too much waits,
     blocks are left out, preferably in a pause.
     For a frame that was lost the last one goes on and fades.
   - With "host" in either setting, the headset uses the device calls in
     voice_sound.h. Reads and writes can both block, so each has its own thread.
   - A file has 16-bit samples, one channel, 8,000 a second. The microphone
     reads its file in real time, starting over each time push-to-talk turns on.
     The earpiece's file is written at the same pace, with silence where nobody
     talks. Its header is right at every second, so it can be read however the
     program ends. */

#ifdef PORT_ONLINE_NATIVE

#ifndef _WIN32
#define _GNU_SOURCE
#endif
#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../runtime/host_faults.h"
#include "../runtime/host_settings.h"
#include "online_bytes.h"
#include "online_host.h"
#include "voice_codec.h"
#include "voice_sound.h"

#if PORT_VOICE_CODEC_BYTES != PORT_VOICE_HEADSET_SIZE
#error the codec's frame is the headset's
#endif

#define BLOCK PORT_VOICE_CODEC_SAMPLES
#define BLOCK_MILLISECONDS PORT_VOICE_FRAME_MILLISECONDS
/* One "ear" per remote talker, then one per controller port for voice mail. */
#define EARS (PORT_VOICE_MAIL_EAR + PORT_VOICE_PORTS)

enum port_voice_sound_kind
{
	port_voice_sound_none,
	port_voice_sound_file,
	port_voice_sound_device
};

/* The game's thread and the two devices' threads share the microphone's blocks
   and the earpiece's talkers. Whoever touches them holds this lock */
static pthread_mutex_t port_voice_sound_lock = PTHREAD_MUTEX_INITIALIZER;

/* ---- the microphone's blocks ---- */

#define MICROPHONE_QUEUE_BLOCKS 12                    /* the most blocks that wait to be sent */
static const int port_voice_before_word = 2;          /* blocks kept while nobody speaks */
static const int port_voice_after_word = 200 / BLOCK_MILLISECONDS;
/* levels, in decibels over one step of a sample */
static const float port_voice_above_quiet = 9.0f;     /* speech is so much louder than the room, */
static const float port_voice_loud_least = 33.0f;     /* and never less than this */
static const float port_voice_quiet_at_first = 30.0f; /* the room, until it is known: port_voice_quiet_room's */
static const float port_voice_quiet_limit = 60.0f;    /* stop raising the room estimate here */
static const float port_voice_quiet_step = 0.04f;     /* 2 decibels a second */

static const float port_voice_quiet_drop = 0.3f;      /* fraction of the gap to a quieter block */
static const int port_voice_quiet_sample = 31;        /* alternating +31 and -31 gives about 30 decibels */

static struct
{
	short block[MICROPHONE_QUEUE_BLOCKS][BLOCK];
	int first, count;
	int ready;                   /* queued speech before any lead-in for the next word */
	int speaking;                /* blocks of speech left, including this one */
	int loud;                    /* the last block was speech by its own level */
	int audible_room;            /* a background above the minimum level was measured */
	int fade;                    /* samples into the earpiece's 340 ms fade */
	float quiet;                 /* the room's level, in decibels */
	struct port_voice_encoder encoder;
	struct port_voice_mask mask;
} port_voice_microphone;

static void microphone_start(void)
{
	memset(&port_voice_microphone, 0, sizeof(port_voice_microphone));
	port_voice_microphone.quiet = port_voice_quiet_at_first;
	port_voice_encoder_start(&port_voice_microphone.encoder);
}

void port_voice_quiet_room(short *samples, int count)
{
	int i;
	for (i = 0; i < count; i++)
		samples[i] = i & 1 ? port_voice_quiet_sample : -port_voice_quiet_sample;
}

static void microphone_drop(void)
{
	port_voice_microphone.first = (port_voice_microphone.first + 1) % MICROPHONE_QUEUE_BLOCKS;
	port_voice_microphone.count--;
	if (port_voice_microphone.ready)
		port_voice_microphone.ready--;
}

/* While nobody speaks, keeps only the last port_voice_before_word blocks, for
   the start of the next word. Blocks of the last word that the game has not
   collected yet come first, so nothing goes before they are gone. */
static void microphone_forget_quiet(void)
{
	if (port_voice_microphone.speaking || port_voice_microphone.ready)
		return;
	while (port_voice_microphone.count > port_voice_before_word)
		microphone_drop();
}

/* Queues one block from the microphone and decides whether somebody speaks.
   In a quiet room the block's loudest sample decides: it has to pass 600, or
   800 right after a loud block, as on the console. Speech between the two is
   then loud in every other block and goes out whole. With an audible
   background it compares the block's level with the room's, which it follows
   at the same time. A full queue loses its oldest block. */
static void microphone_block(const short *samples)
{
	float middle = 0.0f, energy = 0.0f, level;
	int i, next, peak = 0, speech;
	for (i = 0; i < BLOCK; i++)
	{
		int size = abs(samples[i]);
		if (size > peak)
			peak = size;
		middle += (float)samples[i];
	}
	middle /= (float)BLOCK;
	for (i = 0; i < BLOCK; i++)
		energy += ((float)samples[i] - middle) * ((float)samples[i] - middle);
	level = 10.0f * log10f(energy / (float)BLOCK + 1.0f);
	if (level == 0.0f)
		;                                            /* a headset's mute switch, and no room: it teaches nothing */
	else if (level < port_voice_microphone.quiet)
		port_voice_microphone.quiet += port_voice_quiet_drop * (level - port_voice_microphone.quiet);
	else if (port_voice_microphone.quiet < port_voice_quiet_limit)
		port_voice_microphone.quiet += port_voice_quiet_step;

	/* Keep the 9 dB test for microphones with an audible background, even
	   if the voice itself peaks below 600. Require a block close to the
	   estimated floor first, so a word alone cannot switch the rule. */
	if (level > 0.0f && level <= port_voice_microphone.quiet + port_voice_above_quiet)
		port_voice_microphone.audible_room = port_voice_microphone.quiet > port_voice_loud_least;
	if (port_voice_microphone.audible_room)
		speech = level > port_voice_microphone.quiet + port_voice_above_quiet;
	else
		speech = peak > (port_voice_microphone.loud ? 800 : 600);
	port_voice_microphone.loud = speech;
	if (speech)
		port_voice_microphone.speaking = 1 + port_voice_after_word;
	else if (port_voice_microphone.speaking)
		port_voice_microphone.speaking--;
	if (port_voice_microphone.count == MICROPHONE_QUEUE_BLOCKS)
		microphone_drop();                           /* nobody asked in time */
	next = (port_voice_microphone.first + port_voice_microphone.count) % MICROPHONE_QUEUE_BLOCKS;
	memcpy(port_voice_microphone.block[next], samples, sizeof(port_voice_microphone.block[0]));
	port_voice_microphone.count++;
	if (port_voice_microphone.speaking)
		port_voice_microphone.ready = port_voice_microphone.count;
	microphone_forget_quiet();
}

/* ---- the earpiece's talkers ---- */

/* all of these in blocks */
#define EAR_QUEUE_BLOCKS 40                           /* a talker's queue */
static const int port_voice_lead_least = 6;           /* what waits before a talk begins to play */
static const int port_voice_lead_most = 20;
static const int port_voice_lead_step = 2;            /* added after a break in a word */
static const int port_voice_talk_over = 25;           /* so much silence and a talk is over */
static const int port_voice_extra_blocks = 8;         /* allowed above the lead during a pause */
static const int port_voice_loud_limit = EAR_QUEUE_BLOCKS * 3 / 4; /* above this, skip even loud blocks */

/* A loud block must exceed both the fixed threshold and a fraction of the recent peak. */
static const int port_voice_peak_decay_divisor = 50;
static const int port_voice_minimum_mean = 60;        /* mean absolute sample value */
static const int port_voice_peak_fraction_divisor = 4;

struct port_voice_ear
{
	int used;                    /* the decoder has been started */
	int playing;
	int lead;                    /* blocks to wait for before a talk begins to play */
	int loud;                    /* the last block's mean absolute sample value exceeds both the minimum and a quarter of the recent peak */
	int peak;                    /* how loud the talk got lately (a block's mean size) */
	int waited;                  /* blocks since the first one that waits came */
	int silence_after_break;     /* while nothing plays: blocks since the queue ran dry within a word, or 0 for no such break */
	int first, count;
	short block[EAR_QUEUE_BLOCKS][BLOCK];
	struct port_voice_decoder decoder;
};

static struct port_voice_ear port_voice_sound_ears[EARS];

/* Sets the talker's peak and loud from the block just played. The peak falls
   slowly, so loud compares the block with the talk's loudest of late. */
static void ear_level(struct port_voice_ear *ear, const short *block)
{
	int i, level = 0;
	for (i = 0; i < BLOCK; i++)
		level += block[i] < 0 ? -block[i] : block[i];
	level /= BLOCK;
	ear->peak -= ear->peak / port_voice_peak_decay_divisor;
	if (level > ear->peak)
		ear->peak = level;
	ear->loud = level > port_voice_minimum_mean && level * port_voice_peak_fraction_divisor > ear->peak;
}

/* Remove the oldest block from a nonempty earpiece queue. */
static void ear_drop(struct port_voice_ear *ear)
{
	ear->first = (ear->first + 1) % EAR_QUEUE_BLOCKS;
	ear->count--;
}

/* Decode one frame into the talker's queue. A null frame stands for a lost one. */
static void ear_add_frame(struct port_voice_ear *ear, const unsigned char *frame)
{
	if (ear->count == EAR_QUEUE_BLOCKS)
		ear_drop(ear);
	port_voice_decode(&ear->decoder, frame, ear->block[(ear->first + ear->count) % EAR_QUEUE_BLOCKS]);
	ear->count++;
}

/* Mixes one block of sound from all the talkers into the earpiece.
   Each talker waits for enough sound to start. When the queue runs dry,
   the decoder fills one more block as for a lost frame and the mixer fades
   it out. The last queued block's loudness sets the wait for next time.
   A long queue loses extra blocks, preferably during a pause. */
static void earpiece_block(short *samples)
{
	enum { FADE = PORT_VOICE_CODEC_RATE * 340 / 1000 };
	int sum[BLOCK] = {0}, mail[BLOCK] = {0};
	int i, ear_index;
	for (ear_index = 0; ear_index < EARS; ear_index++)
	{
		struct port_voice_ear *ear = &port_voice_sound_ears[ear_index];
		int *mix = ear_index < PORT_VOICE_MAIL_EAR ? sum : mail;
		const short *block;
		if (!ear->used)
			continue;
		if (!ear->playing)
		{
			if (ear->silence_after_break && ++ear->silence_after_break > port_voice_talk_over)
				ear->silence_after_break = 0;
			if (!ear->count || (ear->count < ear->lead && ear->waited++ < ear->lead))
				continue;
			ear->playing = 1;
		}
		if (!ear->count)
		{
			/* nothing more has come: the end of the talk, or of what came
			   in time. One block fades out, then silence */
			port_voice_decode(&ear->decoder, NULL, ear->block[ear->first]);
			ear->playing = 0;
			ear->waited = 0;
			ear->silence_after_break = ear->loud;
			if (ear->loud)
			{
				ear->lead += port_voice_lead_step;
				if (ear->lead > port_voice_lead_most)
					ear->lead = port_voice_lead_most;
			}
			else if (ear->lead > port_voice_lead_least)
				ear->lead--;
			block = ear->block[ear->first];
			for (i = 0; i < BLOCK; i++)
				mix[i] += block[i] * (BLOCK - i) / BLOCK;
			continue;
		}
		block = ear->block[ear->first];
		for (i = 0; i < BLOCK; i++)
			mix[i] += block[i];
		ear_level(ear, block);
		do
			ear_drop(ear);
		while (ear->count > ear->lead + port_voice_extra_blocks && (!ear->loud || ear->count > port_voice_loud_limit));
	}
	/* The port's decoded samples already play at the resting level.
	   The console goes from 1/8 to 1/32, so take three quarters off.
	   Advance even in silence and reverse from the current level. */
	for (i = 0; i < BLOCK; i++)
	{
		if (port_voice_microphone.speaking && port_voice_microphone.fade < FADE)
			port_voice_microphone.fade++;
		else if (!port_voice_microphone.speaking && port_voice_microphone.fade > 0)
			port_voice_microphone.fade--;
		float gain = 1.0f - 0.75f * (float)port_voice_microphone.fade / FADE;
		int sample = (int)(sum[i] * gain) + mail[i];
		samples[i] = (short)(sample > INT16_MAX ? INT16_MAX : sample < INT16_MIN ? INT16_MIN : sample);
	}
}

/* ---- sound files ---- */

/* A WAVE file stores sound in named sections called RIFF chunks.
   Each starts with a four-byte name and the length of the payload.
   The microphone scans for fmt and data. The earpiece writes them consecutively. */
enum
{
	WAVE_NAME_BYTES = 4,
	WAVE_LENGTH_OFFSET = 4,
	WAVE_CHUNK_HEADER = 8,
	WAVE_RIFF_HEADER = WAVE_CHUNK_HEADER + WAVE_NAME_BYTES,
	WAVE_FORMAT_BYTES = 16,
	WAVE_DATA_OFFSET = WAVE_RIFF_HEADER + WAVE_CHUNK_HEADER + WAVE_FORMAT_BYTES,
	WAVE_HEADER_BYTES = WAVE_DATA_OFFSET + WAVE_CHUNK_HEADER,

	/* Offsets from the start of the fmt chunk, including its header. */
	WAVE_ENCODING = 8,
	WAVE_CHANNELS = 10,
	WAVE_RATE = 12,
	WAVE_BYTE_RATE = 16,
	WAVE_ALIGNMENT = 20,
	WAVE_BITS = 22,

	WAVE_PCM = 1,
	WAVE_MONO = 1,
	WAVE_SAMPLE_BITS = 16,
	WAVE_SAMPLE_BYTES = WAVE_SAMPLE_BITS / 8
};

static const long port_voice_in_file_limit = 64 * 1024 * 1024; /* microphone file, in bytes */
static unsigned char *port_voice_in_file;             /* the microphone's whole file, NULL without one */
static const unsigned char *port_voice_in_file_samples;
static unsigned int port_voice_in_file_count;         /* samples in it */
static unsigned int port_voice_in_file_at;            /* the next sample to speak */
static int port_voice_in_file_talking;
static unsigned int port_voice_in_file_time;          /* when its next block is due */

static void file_microphone_close(void)
{
	free(port_voice_in_file);
	port_voice_in_file = NULL;
	port_voice_in_file_samples = NULL;
	port_voice_in_file_count = 0;
	port_voice_in_file_talking = 0;
}

/* Reads the microphone's whole file into memory and finds its samples.
   Returns 1 for a WAVE file of at most 64 MiB with matching PCM format and at least one complete sample.
   Returns 0 and keeps nothing for any other.
   A final data chunk may be shorter than its declared length. */
static int file_microphone_open(const char *name)
{
	FILE *file = fopen(name, "rb");
	long size;
	size_t at = WAVE_RIFF_HEADER, length;
	int format_matches = 0;
	if (!file)
		return 0;
	if (fseek(file, 0, SEEK_END) || (size = ftell(file)) < WAVE_HEADER_BYTES || size > port_voice_in_file_limit ||
		fseek(file, 0, SEEK_SET) || !(port_voice_in_file = (unsigned char *)malloc((size_t)size)) ||
		fread(port_voice_in_file, 1, (size_t)size, file) != (size_t)size)
	{
		fclose(file);
		file_microphone_close();
		return 0;
	}
	fclose(file);
	length = (size_t)size;
	if (memcmp(port_voice_in_file, "RIFF", WAVE_NAME_BYTES) ||
		memcmp(port_voice_in_file + WAVE_CHUNK_HEADER, "WAVE", WAVE_NAME_BYTES))
		at = length;
	while (at + WAVE_CHUNK_HEADER <= length)
	{
		const unsigned char *chunk = port_voice_in_file + at;
		size_t bytes = port_read_le32(chunk + WAVE_LENGTH_OFFSET);
		at += WAVE_CHUNK_HEADER;
		if (bytes > length - at)
			bytes = length - at;
		if (!memcmp(chunk, "fmt ", WAVE_NAME_BYTES) && bytes >= WAVE_FORMAT_BYTES)
			format_matches = port_read_le16(chunk + WAVE_ENCODING) == WAVE_PCM &&
				port_read_le16(chunk + WAVE_CHANNELS) == WAVE_MONO &&
				port_read_le32(chunk + WAVE_RATE) == PORT_VOICE_CODEC_RATE &&
				port_read_le16(chunk + WAVE_BITS) == WAVE_SAMPLE_BITS;
		else if (!memcmp(chunk, "data", WAVE_NAME_BYTES))
		{
			port_voice_in_file_samples = chunk + WAVE_CHUNK_HEADER;
			port_voice_in_file_count = (unsigned int)(bytes / WAVE_SAMPLE_BYTES);
			break;
		}
		at += bytes + (bytes & 1);
	}
	if (format_matches && port_voice_in_file_count)
		return 1;
	file_microphone_close();
	return 0;
}

/* Feeds the microphone the file blocks due by now. Each press of the
   talk button starts the file over. Releasing it discards unsent blocks.
   After the file ends, the microphone supplies silence until release. */
static void file_microphone_run(int talking, unsigned int now)
{
	if (talking && !port_voice_in_file_talking)
	{
		port_voice_in_file_at = 0;
		port_voice_in_file_time = now + BLOCK_MILLISECONDS;
	}
	if (!talking && port_voice_in_file_talking)
	{
		/* the push to talk is let go: what was not sent yet stays unsaid */
		port_voice_microphone.count = port_voice_microphone.ready = 0;
		port_voice_microphone.speaking = port_voice_microphone.loud = 0;
	}
	port_voice_in_file_talking = talking;
	while (talking && (int)(now - port_voice_in_file_time) >= 0)
	{
		short samples[BLOCK];
		int i;
		for (i = 0; i < BLOCK; i++)
		{
			if (port_voice_in_file_at < port_voice_in_file_count)
			{
				samples[i] = (short)port_read_le16(port_voice_in_file_samples + WAVE_SAMPLE_BYTES * port_voice_in_file_at);
				port_voice_in_file_at++;
			}
			else
				samples[i] = 0;
		}
		microphone_block(samples);
		port_voice_in_file_time += BLOCK_MILLISECONDS;
	}
}

static FILE *port_voice_out_file;                     /* the earpiece's file */
static unsigned int port_voice_out_blocks;
static unsigned int port_voice_out_time;
static enum port_voice_sound_kind port_voice_out_kind;

/* Writes the header of the earpiece's file with the lengths for the blocks written so far,
   then goes back to the end for the next block. Returns 1 if all of it worked. */
static int file_earpiece_header(void)
{
	unsigned char header[WAVE_HEADER_BYTES];
	unsigned char *fmt = header + WAVE_RIFF_HEADER;
	unsigned char *data = header + WAVE_DATA_OFFSET;
	unsigned int bytes = port_voice_out_blocks * BLOCK * WAVE_SAMPLE_BYTES;
	memcpy(header, "RIFF", WAVE_NAME_BYTES);
	port_write_le32(header + WAVE_LENGTH_OFFSET, WAVE_HEADER_BYTES - WAVE_CHUNK_HEADER + bytes);
	memcpy(header + WAVE_CHUNK_HEADER, "WAVE", WAVE_NAME_BYTES);
	memcpy(fmt, "fmt ", WAVE_NAME_BYTES);
	port_write_le32(fmt + WAVE_LENGTH_OFFSET, WAVE_FORMAT_BYTES);
	port_write_le16(fmt + WAVE_ENCODING, WAVE_PCM);
	port_write_le16(fmt + WAVE_CHANNELS, WAVE_MONO);
	port_write_le32(fmt + WAVE_RATE, PORT_VOICE_CODEC_RATE);
	port_write_le32(fmt + WAVE_BYTE_RATE, PORT_VOICE_CODEC_RATE * WAVE_SAMPLE_BYTES);
	port_write_le16(fmt + WAVE_ALIGNMENT, WAVE_SAMPLE_BYTES);
	port_write_le16(fmt + WAVE_BITS, WAVE_SAMPLE_BITS);
	memcpy(data, "data", WAVE_NAME_BYTES);
	port_write_le32(data + WAVE_LENGTH_OFFSET, bytes);
	return !fseek(port_voice_out_file, 0, SEEK_SET) &&
		fwrite(header, 1, sizeof(header), port_voice_out_file) == sizeof(header) &&
		!fseek(port_voice_out_file, 0, SEEK_END) && !fflush(port_voice_out_file);
}

static void file_earpiece_close(void)
{
	if (port_voice_out_file)
	{
		int complete = file_earpiece_header();
		if (fclose(port_voice_out_file) || !complete)
			fputs("voice: the earpiece file did not close cleanly\n", stderr);
		port_voice_out_file = NULL;
	}
}

static int file_earpiece_open(const char *name)
{
	port_voice_out_file = fopen(name, "wb");
	if (!port_voice_out_file)
		return 0;
	port_voice_out_blocks = 0;
	port_voice_out_time = port_net_milliseconds() + BLOCK_MILLISECONDS;
	if (file_earpiece_header())
		return 1;
	fclose(port_voice_out_file);
	port_voice_out_file = NULL;
	return 0;
}

static void file_earpiece_run(unsigned int now)
{
	while ((int)(now - port_voice_out_time) >= 0)
	{
		short samples[BLOCK];
		unsigned char bytes[WAVE_SAMPLE_BYTES * BLOCK];
		int i;
		earpiece_block(samples);
		for (i = 0; i < BLOCK; i++)
			port_write_le16(bytes + WAVE_SAMPLE_BYTES * i, (unsigned short)samples[i]);
		if (fwrite(bytes, 1, sizeof(bytes), port_voice_out_file) != sizeof(bytes))
			goto failed;
		port_voice_out_blocks++;
		port_voice_out_time += BLOCK_MILLISECONDS;
		if (port_voice_out_blocks % (1000 / BLOCK_MILLISECONDS) == 0 && !file_earpiece_header())
			goto failed;
	}
	return;
failed:
	file_earpiece_close();
	port_voice_out_kind = port_voice_sound_none;
	fputs("voice: writing the earpiece file failed\n", stderr);
}

/* ---- the host's own sound: a device to record from and one to play on,
   each with a thread ---- */

struct port_voice_device_loop
{
	struct port_voice_device *device;
	pthread_t thread;
	int running;
	int stop;
};

static struct port_voice_device_loop port_voice_recording, port_voice_playing;

/* One thread records microphone blocks and the other plays earpiece blocks.
   Each holds the lock only while processing one block in memory and waits for
   the device without it. Both first call port_host_fault_stack (port/runtime/host_faults.h).

   On Linux each host-created thread needs an alternate stack for fault reports.
   Programs that use this file link sse_fixup.c on x86 or arm_faults.c on ARM.
   On Windows the host layer supplies the call, which reports whether the program
   has the startup code that reserves room for fault reports. */
static void *device_record_thread(void *unused)
{
	short samples[BLOCK];
	(void)unused;
	port_host_fault_stack();
	while (!__atomic_load_n(&port_voice_recording.stop, __ATOMIC_ACQUIRE) &&
		port_voice_device_read(port_voice_recording.device, samples, BLOCK) >= 0)
	{
		pthread_mutex_lock(&port_voice_sound_lock);
		microphone_block(samples);
		pthread_mutex_unlock(&port_voice_sound_lock);
	}
	return NULL;
}

/* Play one block and return the device's result. It returns 0 even if the device
   has gone away, or -1 on Windows for a wrong direction or length.
   The app waits for this write to finish before pausing and holds the next one
   until it resumes or receives a stop request.
   Its build includes port/compat/not_x86/app_calls.h from the command line. */
static int device_play(const short *samples)
{
	int result;
#ifdef PORT_APP
	port_app_output_begin();
#endif
	result = port_voice_device_write(port_voice_playing.device, samples, BLOCK);
#ifdef PORT_APP
	port_app_output_end();
#endif
	return result;
}

static void *device_play_thread(void *unused)
{
	short samples[BLOCK];
	(void)unused;
	port_host_fault_stack();
	while (!__atomic_load_n(&port_voice_playing.stop, __ATOMIC_ACQUIRE))
	{
		pthread_mutex_lock(&port_voice_sound_lock);
		earpiece_block(samples);
		pthread_mutex_unlock(&port_voice_sound_lock);
		if (device_play(samples) < 0)
			break;
	}
	return NULL;
}

/* Allocates the device and starts its recording or playback thread. Returns 1 on success.
   The caller holds the lock. The thread takes it after reading a microphone block or
   before preparing an earpiece block. */
static int device_start(struct port_voice_device_loop *loop, int record, const char *what, void *(*thread)(void *))
{
	loop->device = port_voice_device_open(record, what);
	if (!loop->device)
		return 0;
	loop->stop = 0;
	loop->running = !pthread_create(&loop->thread, NULL, thread, NULL);
	if (loop->running)
		return 1;
	port_voice_device_close(loop->device);
	loop->device = NULL;
	return 0;
}

/* Stops the device thread, waits for it to finish and closes the device.
   Call without holding the lock because the thread may need it to finish. */
static void device_stop(struct port_voice_device_loop *loop)
{
	if (loop->running)
	{
		__atomic_store_n(&loop->stop, 1, __ATOMIC_RELEASE);
		pthread_join(loop->thread, NULL);
		port_voice_device_close(loop->device);
		loop->device = NULL;
		loop->running = 0;
	}
}

void port_voice_device_tell(int record, enum port_voice_device_news news, int *told)
{
	enum { TOLD_MOST = 8 };
	static const char *const words[] = {
		" has no sound device now, looking for one every two seconds: plug it in, or switch it on",
		"'s sound device stopped, looking for one every two seconds",
		" has a sound device again" };
	if (*told < TOLD_MOST)
		fprintf(stderr, "voice: %s%s%s\n", record ? "the microphone" : "the earpiece", words[news],
			*told + 1 == TOLD_MOST ? " (more of this is not said)" : "");
	++*told;
}

/* ---- the settings ---- */

static char *port_voice_in_name, *port_voice_out_name; /* device or file names from the last settings check */
static enum port_voice_sound_kind port_voice_in_kind;
static int port_voice_sound_on;

static int same_name(const char *a, const char *b)
{
	return a == b || (a && b && !strcmp(a, b));
}

/* at the end of the program the earpiece's file is made whole if the lock is free. The app unloads the
   game's code after that, so there the threads end first */
static void port_voice_sound_end(void)
{
#ifdef PORT_APP
	device_stop(&port_voice_recording);
	device_stop(&port_voice_playing);
	file_microphone_close();
#endif
	if (!pthread_mutex_trylock(&port_voice_sound_lock))
	{
		file_earpiece_close();
		if (port_voice_out_kind == port_voice_sound_file)
			port_voice_out_kind = port_voice_sound_none;
		pthread_mutex_unlock(&port_voice_sound_lock);
	}
}

static char *copy_name(const char *name)
{
	return name ? strdup(name) : NULL;
}

/* Sets up the microphone or earpiece that its setting names, either a host device
   or a sound file. Each runs with the lock held and reports if setup fails. */
static void microphone_open(const char *name)
{
	int host = !strcmp(name, "host");
	if (host && device_start(&port_voice_recording, 1, "Voice microphone", device_record_thread))
		port_voice_in_kind = port_voice_sound_device;
	else if (host)
		fputs("voice: the system's sound library is not there, the microphone is silent. See whether other programs can record "
			"here, and start the game again\n", stderr);
	else if (file_microphone_open(name))
		port_voice_in_kind = port_voice_sound_file;
	else
		fprintf(stderr, "voice: %s is not a 16-bit sound file of one channel at 8,000 samples a second, the microphone is silent. "
			"Name such a file in PORT_ONLINE_HEADSET_MICROPHONE, or host for the PC's own\n", name);
}

static void earpiece_open(const char *name)
{
	int host = !strcmp(name, "host");
	if (host && device_start(&port_voice_playing, 0, "Voice", device_play_thread))
		port_voice_out_kind = port_voice_sound_device;
	else if (host)
		fputs("voice: the system's sound library is not there, the earpiece is silent. See whether other programs play sound "
			"here, and start the game again\n", stderr);
	else if (file_earpiece_open(name))
		port_voice_out_kind = port_voice_sound_file;
	else
		fprintf(stderr, "voice: %s cannot be written, the earpiece is silent. Name another file in PORT_ONLINE_HEADSET_EARPIECE, "
			"or host for the PC's own sound\n", name);
}

int port_voice_sound_settings(void)
{
	static int ending;
	const char *in = port_setting("PORT_ONLINE_HEADSET_MICROPHONE"), *out = port_setting("PORT_ONLINE_HEADSET_EARPIECE");
	if (same_name(in, port_voice_in_name) && same_name(out, port_voice_out_name))
		return port_voice_sound_on;
	device_stop(&port_voice_recording);
	device_stop(&port_voice_playing);
	pthread_mutex_lock(&port_voice_sound_lock);
	file_microphone_close();
	file_earpiece_close();
	free(port_voice_in_name);
	free(port_voice_out_name);
	port_voice_in_name = copy_name(in);
	port_voice_out_name = copy_name(out);
	microphone_start();
	memset(port_voice_sound_ears, 0, sizeof(port_voice_sound_ears));
	port_voice_in_kind = port_voice_sound_none;
	port_voice_out_kind = port_voice_sound_none;
	if (in)
		microphone_open(in);
	if (out)
		earpiece_open(out);
#ifdef PORT_APP
	if ((in || out) && !ending)
#else
	if (port_voice_out_kind == port_voice_sound_file && !ending)
#endif
		ending = !atexit(port_voice_sound_end);
	port_voice_sound_on = in || out;
	pthread_mutex_unlock(&port_voice_sound_lock);
	return port_voice_sound_on;
}

/* ---- the headset's calls ---- */

int port_voice_sound_capture(int talking, const float *mask, unsigned char *frame)
{
	int given = 0;
	pthread_mutex_lock(&port_voice_sound_lock);
	if (port_voice_out_kind == port_voice_sound_file)
		file_earpiece_run(port_net_milliseconds());
	if (port_voice_in_kind == port_voice_sound_file)
		file_microphone_run(talking, port_net_milliseconds());
	if (port_voice_microphone.ready)
	{
		short *block = port_voice_microphone.block[port_voice_microphone.first];
		if (mask)
			port_voice_mask_block(&port_voice_microphone.mask, mask[0], mask[1], block, block);
		port_voice_encode(&port_voice_microphone.encoder, block, frame);
		microphone_drop();
		microphone_forget_quiet();
		given = 1;
	}
	pthread_mutex_unlock(&port_voice_sound_lock);
	return given;
}

void port_voice_sound_play(unsigned int ear_index, const unsigned char *frame)
{
	struct port_voice_ear *ear;
	if (ear_index >= EARS)
		return;
	pthread_mutex_lock(&port_voice_sound_lock);
	ear = &port_voice_sound_ears[ear_index];
	if (port_voice_out_kind != port_voice_sound_none && (frame || ear->used))
	{
		if (!ear->used)
		{
			ear->used = 1;
			ear->lead = port_voice_lead_least;
			port_voice_decoder_start(&ear->decoder);
		}
		/* a lost frame only matters in the middle of a talk */
		if (frame || ear->count)
			ear_add_frame(ear, frame);
	}
	if (port_voice_out_kind == port_voice_sound_file)
		file_earpiece_run(port_net_milliseconds());
	pthread_mutex_unlock(&port_voice_sound_lock);
}

int port_voice_sound_left(unsigned int ear_index)
{
	const struct port_voice_ear *ear;
	int left = -1;
	if (ear_index >= EARS)
		return -1;
	pthread_mutex_lock(&port_voice_sound_lock);
	ear = &port_voice_sound_ears[ear_index];
	if (port_voice_out_kind != port_voice_sound_none)
	{
		if (ear->playing)
			left = ear->count * BLOCK_MILLISECONDS;
		else if (ear->silence_after_break)
			left = 0;            /* dry in a word: it needs the next piece at once */
	}
	pthread_mutex_unlock(&port_voice_sound_lock);
	return left;
}

#else

/* an empty file is not valid C; the port stays offline */
typedef int port_online_voice_sound_offline;

#endif
