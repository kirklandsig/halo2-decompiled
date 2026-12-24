/* port: the sound headset (voice_sound.h): a microphone and an earpiece for
   the voice engine, each either the host's own sound or a sound file.
   Host code. The host's own sound is a device of voice_sound.h's: here the
   sound server of a POSIX desktop, between the two "#ifndef _WIN32"
   lines; voice_sound_windows.c has the wave devices of Windows. The rest
   is shared, written against C's library and POSIX's threads, which a
   Windows build gets from the runtime's host layer (port/runtime/windows).
   The two threads it starts call the runtime's port_host_fault_stack
   (port/runtime/host_faults.h) first of all, as every host thread the
   port starts itself does: on Linux that gives the thread an alternate
   signal stack, so a stack overflow on it is reported instead of ending
   the run with nothing written; on Windows the host layer's thread start
   keeps the room already, and the call does nothing. A
   program that links this file therefore links the runtime's file with
   that call too (on Linux its fix-up of aligned SSE moves, on Windows
   its host layer).

   - The microphone gives 20 ms blocks at 8,000 samples a second. A block
     is sent only while somebody speaks: while its level is well above the
     quiet of the room (which is followed all the time), and a little after,
     so words keep their ends. The two blocks before a word begins are sent
     with it, so it keeps its start too. voice_codec.c packs a block into
     the nine bytes of a frame.
   - The earpiece plays every talker at once, each with a decoder and a
     queue of its own. The game sends voice about 12 times a second, so a
     talker's frames come several at a time: a talk begins to play when
     enough has come to last until the next ones (port_voice_lead_least to
     _most blocks, more after each time it ran dry in the middle of a word,
     less after talks that did not). When more waits than that, quiet blocks
     are left out until it has caught up. A frame that was lost is played as
     the last one going on and fading.
   - The host's own sound ("host" in the two settings; "pulse", its first
     name, means the same) is a device that is read or written in blocks,
     and both wait, so each has a thread. On a POSIX desktop it is the
     sound server, reached through its simple client library, loaded at run
     time (as port/sound's output is), so the port needs nothing of it to
     build or to run without. PORT_ONLINE_HEADSET_LIBRARY names another
     library with the same calls to load in its place (a test's).
   - A file: 16-bit samples, one channel, 8,000 a second. The microphone's
     is spoken from its start each time the port's talk goes on, at the
     pace of the clock; the earpiece's is written at the same pace, with
     silence where nobody talks, and its header is right at every second,
     so it can be read however the program ends. */

#ifdef PORT_ONLINE_NATIVE

#ifndef _WIN32
#define _GNU_SOURCE
#include <dlfcn.h>
#include <time.h>
#endif
#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../runtime/host_faults.h"
#include "online_host.h"
#include "voice_codec.h"
#include "voice_sound.h"

#if PORT_VOICE_CODEC_BYTES != PORT_VOICE_HEADSET_SIZE
#error the codec's frame is the headset's
#endif

#define BLOCK PORT_VOICE_CODEC_SAMPLES
#define BLOCK_MILLISECONDS PORT_VOICE_FRAME_MILLISECONDS
#define EARS (PORT_VOICE_MAIL_EAR + PORT_VOICE_PORTS)

enum port_voice_sound_kind
{
	port_voice_sound_none,
	port_voice_sound_file,
	port_voice_sound_server
};

/* everything below, except where a thread's own part is named */
static pthread_mutex_t port_voice_sound_lock = PTHREAD_MUTEX_INITIALIZER;

/* ---- the microphone's blocks ---- */

#define MICROPHONE_ROOM 12
static const int port_voice_before_word = 2;          /* blocks kept while nobody speaks */
static const int port_voice_after_word = 15;          /* blocks sent after the last loud one */
static const float port_voice_above_quiet = 9.0f;     /* decibels */
static const float port_voice_loud_least = 33.0f;     /* decibels over one step of a sample */

static struct
{
	short block[MICROPHONE_ROOM][BLOCK];
	int first, count;
	int speaking;                /* blocks still to be sent after the last loud one */
	float quiet;                 /* the room's level, in decibels */
	struct port_voice_encoder encoder;
	struct port_voice_mask mask;
} port_voice_microphone;

static void microphone_start(void)
{
	memset(&port_voice_microphone, 0, sizeof(port_voice_microphone));
	port_voice_microphone.quiet = 30.0f;
	port_voice_encoder_start(&port_voice_microphone.encoder);
}

static void microphone_drop(void)
{
	port_voice_microphone.first = (port_voice_microphone.first + 1) % MICROPHONE_ROOM;
	port_voice_microphone.count--;
}

static void microphone_block(const short *samples)
{
	float middle = 0.0f, energy = 0.0f, level;
	int i;
	for (i = 0; i < BLOCK; i++)
		middle += (float)samples[i];
	middle /= (float)BLOCK;
	for (i = 0; i < BLOCK; i++)
		energy += ((float)samples[i] - middle) * ((float)samples[i] - middle);
	level = 10.0f * log10f(energy / (float)BLOCK + 1.0f);
	if (level < port_voice_microphone.quiet)
		port_voice_microphone.quiet += 0.3f * (level - port_voice_microphone.quiet);
	else if (port_voice_microphone.quiet < 60.0f)
		port_voice_microphone.quiet += 0.04f;        /* 2 decibels a second */
	if (level > port_voice_microphone.quiet + port_voice_above_quiet && level > port_voice_loud_least)
		port_voice_microphone.speaking = port_voice_after_word;
	else if (port_voice_microphone.speaking)
		port_voice_microphone.speaking--;
	if (port_voice_microphone.count == MICROPHONE_ROOM)
		microphone_drop();                           /* nobody asked in time */
	memcpy(port_voice_microphone.block[(port_voice_microphone.first + port_voice_microphone.count) % MICROPHONE_ROOM],
		samples, sizeof(port_voice_microphone.block[0]));
	port_voice_microphone.count++;
	while (!port_voice_microphone.speaking && port_voice_microphone.count > port_voice_before_word)
		microphone_drop();
}

/* ---- the earpiece's talkers ---- */

#define EAR_ROOM 40
static const int port_voice_lead_least = 6;
static const int port_voice_lead_most = 20;

struct port_voice_ear
{
	int used;                    /* the decoder has been started */
	int playing;
	int lead;                    /* blocks to wait for before a talk begins to play */
	int loud;                    /* the last block played was about as loud as the talk gets */
	int peak;                    /* how loud the talk got lately (a block's mean size) */
	int waited;                  /* blocks since the first one that waits came */
	int first, count;
	short block[EAR_ROOM][BLOCK];
	struct port_voice_decoder decoder;
};

static struct port_voice_ear port_voice_sound_ears[EARS];

static void ear_level(struct port_voice_ear *ear, const short *block)
{
	int i, level = 0;
	for (i = 0; i < BLOCK; i++)
		level += block[i] < 0 ? -block[i] : block[i];
	level /= BLOCK;
	ear->peak -= ear->peak / 50;
	if (level > ear->peak)
		ear->peak = level;
	ear->loud = level > 60 && level * 4 > ear->peak;
}

static void ear_block(struct port_voice_ear *ear, const unsigned char *frame)
{
	if (ear->count == EAR_ROOM)
	{
		ear->first = (ear->first + 1) % EAR_ROOM;
		ear->count--;
	}
	port_voice_decode(&ear->decoder, frame, ear->block[(ear->first + ear->count) % EAR_ROOM]);
	ear->count++;
}

/* the next block of everything that plays */
static void earpiece_block(short *samples)
{
	int sum[BLOCK], i, k;
	memset(sum, 0, sizeof(sum));
	for (k = 0; k < EARS; k++)
	{
		struct port_voice_ear *ear = &port_voice_sound_ears[k];
		const short *block;
		if (!ear->used)
			continue;
		if (!ear->playing)
		{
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
			if (ear->loud)
				ear->lead = ear->lead + 2 > port_voice_lead_most ? port_voice_lead_most : ear->lead + 2;
			else if (ear->lead > port_voice_lead_least)
				ear->lead--;
			block = ear->block[ear->first];
			for (i = 0; i < BLOCK; i++)
				sum[i] += block[i] * (BLOCK - i) / BLOCK;
			continue;
		}
		block = ear->block[ear->first];
		for (i = 0; i < BLOCK; i++)
			sum[i] += block[i];
		ear_level(ear, block);
		do
		{
			ear->first = (ear->first + 1) % EAR_ROOM;
			ear->count--;
		}
		while (ear->count > ear->lead + 8 && (!ear->loud || ear->count > EAR_ROOM * 3 / 4));
	}
	for (i = 0; i < BLOCK; i++)
		samples[i] = (short)(sum[i] > 32767 ? 32767 : sum[i] < -32768 ? -32768 : sum[i]);
}

/* ---- sound files ---- */

static unsigned int file_number(const unsigned char *in, int bytes)
{
	unsigned int value = 0;
	while (bytes-- > 0)
		value = value << 8 | in[bytes];
	return value;
}

static void file_put_number(unsigned char *out, unsigned int value)
{
	out[0] = (unsigned char)value;
	out[1] = (unsigned char)(value >> 8);
	out[2] = (unsigned char)(value >> 16);
	out[3] = (unsigned char)(value >> 24);
}

static unsigned char *port_voice_file;                /* the microphone's file */
static const unsigned char *port_voice_file_samples;
static unsigned int port_voice_file_count;            /* samples in it */
static unsigned int port_voice_file_at;
static int port_voice_file_talking;
static unsigned int port_voice_file_time;             /* when its next block is due */

static void file_microphone_close(void)
{
	free(port_voice_file);
	port_voice_file = NULL;
	port_voice_file_samples = NULL;
	port_voice_file_count = 0;
	port_voice_file_talking = 0;
}

static int file_microphone_open(const char *name)
{
	FILE *file = fopen(name, "rb");
	long size;
	size_t at = 12, length;
	int right = 0;
	if (!file)
		return 0;
	if (fseek(file, 0, SEEK_END) || (size = ftell(file)) < 44 || size > 0x4000000 || fseek(file, 0, SEEK_SET) ||
		!(port_voice_file = (unsigned char *)malloc((size_t)size)) || fread(port_voice_file, 1, (size_t)size, file) != (size_t)size)
	{
		fclose(file);
		file_microphone_close();
		return 0;
	}
	fclose(file);
	length = (size_t)size;
	if (memcmp(port_voice_file, "RIFF", 4) || memcmp(port_voice_file + 8, "WAVE", 4))
		at = length;
	while (at + 8 <= length)
	{
		const unsigned char *chunk = port_voice_file + at;
		size_t bytes = file_number(chunk + 4, 4);
		at += 8;
		if (bytes > length - at)
			bytes = length - at;
		if (!memcmp(chunk, "fmt ", 4) && bytes >= 16)
			right = file_number(chunk + 8, 2) == 1 && file_number(chunk + 10, 2) == 1 &&
				file_number(chunk + 12, 4) == PORT_VOICE_CODEC_RATE && file_number(chunk + 22, 2) == 16;
		else if (!memcmp(chunk, "data", 4))
		{
			port_voice_file_samples = chunk + 8;
			port_voice_file_count = (unsigned int)(bytes / 2);
			break;
		}
		at += bytes + (bytes & 1);
	}
	if (right && port_voice_file_count)
		return 1;
	file_microphone_close();
	return 0;
}

/* the blocks of the file that are due */
static void file_microphone_run(int talking, unsigned int now)
{
	if (talking && !port_voice_file_talking)
	{
		port_voice_file_at = 0;
		port_voice_file_time = now + BLOCK_MILLISECONDS;
	}
	if (!talking && port_voice_file_talking)
	{
		/* the push to talk is let go: what was not sent yet stays unsaid */
		port_voice_microphone.count = 0;
		port_voice_microphone.speaking = 0;
	}
	port_voice_file_talking = talking;
	while (talking && (int)(now - port_voice_file_time) >= 0)
	{
		short samples[BLOCK];
		int i;
		for (i = 0; i < BLOCK; i++)
		{
			samples[i] = port_voice_file_at < port_voice_file_count ?
				(short)file_number(port_voice_file_samples + 2 * port_voice_file_at, 2) : 0;
			if (port_voice_file_at < port_voice_file_count)
				port_voice_file_at++;
		}
		microphone_block(samples);
		port_voice_file_time += BLOCK_MILLISECONDS;
	}
}

static FILE *port_voice_out;                          /* the earpiece's file */
static unsigned int port_voice_out_blocks;
static unsigned int port_voice_out_time;
static enum port_voice_sound_kind port_voice_out_kind;

static int file_earpiece_header(void)
{
	static const unsigned char plain[44] = {
		'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 1, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 16, 0, 'd', 'a', 't', 'a', 0, 0, 0, 0 };
	unsigned char header[44];
	unsigned int bytes = port_voice_out_blocks * BLOCK * 2;
	memcpy(header, plain, sizeof(header));
	file_put_number(header + 4, 36 + bytes);
	file_put_number(header + 24, PORT_VOICE_CODEC_RATE);
	file_put_number(header + 28, PORT_VOICE_CODEC_RATE * 2);
	file_put_number(header + 40, bytes);
	return !fseek(port_voice_out, 0, SEEK_SET) &&
		fwrite(header, 1, sizeof(header), port_voice_out) == sizeof(header) &&
		!fseek(port_voice_out, 0, SEEK_END) && !fflush(port_voice_out);
}

static void file_earpiece_close(void)
{
	if (port_voice_out)
	{
		int complete = file_earpiece_header();
		if (fclose(port_voice_out) || !complete)
			fputs("voice: the earpiece file did not close cleanly\n", stderr);
		port_voice_out = NULL;
	}
}

static int file_earpiece_open(const char *name)
{
	port_voice_out = fopen(name, "wb");
	if (!port_voice_out)
		return 0;
	port_voice_out_blocks = 0;
	port_voice_out_time = port_net_milliseconds() + BLOCK_MILLISECONDS;
	if (file_earpiece_header())
		return 1;
	fclose(port_voice_out);
	port_voice_out = NULL;
	return 0;
}

static void file_earpiece_run(unsigned int now)
{
	while ((int)(now - port_voice_out_time) >= 0)
	{
		short samples[BLOCK];
		unsigned char bytes[2 * BLOCK];
		int i;
		earpiece_block(samples);
		for (i = 0; i < BLOCK; i++)
		{
			bytes[2 * i] = (unsigned char)samples[i];
			bytes[2 * i + 1] = (unsigned char)((unsigned short)samples[i] >> 8);
		}
		if (fwrite(bytes, 1, sizeof(bytes), port_voice_out) != sizeof(bytes))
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

#ifndef _WIN32

/* the device of a POSIX desktop: its sound server, through the simple
   client library's public interface: its numbers for signed 16-bit
   little-endian samples and the two directions, and its structures */
enum { server_play = 1, server_record = 2, server_s16le = 3 };
struct server_format { int format; uint32_t rate; uint8_t channels; };
struct server_buffer { uint32_t most, lead, before, least, piece; };
struct pa_simple;

static void *port_voice_library;
static struct pa_simple *(*server_new)(const char *, const char *, int, const char *, const char *,
	const struct server_format *, const void *, const struct server_buffer *, int *);
static void (*server_free)(struct pa_simple *);
static int (*server_read)(struct pa_simple *, void *, size_t, int *);
static int (*server_write)(struct pa_simple *, const void *, size_t, int *);

static int server_library(void)
{
	const char *name = getenv("PORT_ONLINE_HEADSET_LIBRARY");
	void *found[4];
	if (port_voice_library)
		return 1;
	port_voice_library = dlopen(name && *name ? name : "libpulse-simple.so.0", RTLD_NOW | RTLD_LOCAL);
	if (!port_voice_library)
		return 0;
	found[0] = dlsym(port_voice_library, "pa_simple_new");
	found[1] = dlsym(port_voice_library, "pa_simple_free");
	found[2] = dlsym(port_voice_library, "pa_simple_read");
	found[3] = dlsym(port_voice_library, "pa_simple_write");
	if (found[0] && found[1] && found[2] && found[3])
	{
		/* bytes, since C has no conversion from an object's pointer to a
		   function's */
		memcpy(&server_new, &found[0], sizeof(server_new));
		memcpy(&server_free, &found[1], sizeof(server_free));
		memcpy(&server_read, &found[2], sizeof(server_read));
		memcpy(&server_write, &found[3], sizeof(server_write));
		return 1;
	}
	dlclose(port_voice_library);
	port_voice_library = NULL;
	return 0;
}

/* A device is the library's stream. A stream ends for good when the sound
   server does (it is started anew, or the user signs out of it), so one
   that failed is let go and asked for again every DEVICE_AGAIN blocks;
   until it opens, the read gives silence and the write plays nothing, each
   at its own pace, as on Windows (voice_sound_windows.c) */
#define DEVICE_AGAIN (2000 / BLOCK_MILLISECONDS)

struct port_voice_device
{
	struct pa_simple *stream;
	int record;
	int waited;                  /* blocks without a stream since the last try */
	const char *what;
};

static struct pa_simple *device_stream(const struct port_voice_device *device)
{
	const struct server_format format = { server_s16le, PORT_VOICE_CODEC_RATE, 1 };
	/* 60 ms ahead to play, 20 ms a piece to record */
	const struct server_buffer buffer = { (uint32_t)-1, BLOCK * 2 * 3, (uint32_t)-1, (uint32_t)-1, BLOCK * 2 };
	return server_new(NULL, "Halo 2", device->record ? server_record : server_play, NULL, device->what, &format,
		NULL, &buffer, NULL);
}

struct port_voice_device *port_voice_device_open(int record, const char *what)
{
	struct port_voice_device *device;
	if (!server_library() || !(device = (struct port_voice_device *)calloc(1, sizeof(*device))))
		return NULL;
	device->record = record;
	device->what = what;
	device->stream = device_stream(device);
	if (device->stream)
		return device;
	free(device);
	return NULL;
}

/* 1 with a stream; 0 after a block's time without one */
static int device_ready(struct port_voice_device *device)
{
	const struct timespec block = { 0, BLOCK_MILLISECONDS * 1000000L };
	if (!device->stream && ++device->waited >= DEVICE_AGAIN)
	{
		device->waited = 0;
		device->stream = device_stream(device);
	}
	if (device->stream)
		return 1;
	nanosleep(&block, NULL);
	return 0;
}

static void device_failed(struct port_voice_device *device)
{
	server_free(device->stream);
	device->stream = NULL;
	device->waited = 0;
}

int port_voice_device_read(struct port_voice_device *device, short *samples, int count)
{
	if (device_ready(device))
	{
		if (server_read(device->stream, samples, (size_t)count * sizeof(*samples), NULL) >= 0)
			return 0;
		device_failed(device);
	}
	memset(samples, 0, (size_t)count * sizeof(*samples));
	return 0;
}

int port_voice_device_write(struct port_voice_device *device, const short *samples, int count)
{
	if (device_ready(device) && server_write(device->stream, samples, (size_t)count * sizeof(*samples), NULL) < 0)
		device_failed(device);
	return 0;
}

void port_voice_device_close(struct port_voice_device *device)
{
	if (device->stream)
		server_free(device->stream);
	free(device);
}

#endif /* not _WIN32: the POSIX desktop's device */

struct port_voice_server
{
	struct port_voice_device *stream;
	pthread_t thread;
	int running;
	int stop;
};

static struct port_voice_server port_voice_server_in, port_voice_server_out;

/* the two threads: each waits in the device, and takes the lock only for
   a block in memory. First of all each asks the runtime for its alternate
   signal stack (host_faults.h), so a stack overflow on it is reported */
static void *server_record_thread(void *unused)
{
	short samples[BLOCK];
	(void)unused;
	port_host_fault_stack();
	while (!__atomic_load_n(&port_voice_server_in.stop, __ATOMIC_ACQUIRE) && port_voice_device_read(port_voice_server_in.stream, samples, BLOCK) >= 0)
	{
		pthread_mutex_lock(&port_voice_sound_lock);
		microphone_block(samples);
		pthread_mutex_unlock(&port_voice_sound_lock);
	}
	return NULL;
}

static void *server_play_thread(void *unused)
{
	short samples[BLOCK];
	(void)unused;
	port_host_fault_stack();
	while (!__atomic_load_n(&port_voice_server_out.stop, __ATOMIC_ACQUIRE))
	{
		pthread_mutex_lock(&port_voice_sound_lock);
		earpiece_block(samples);
		pthread_mutex_unlock(&port_voice_sound_lock);
#ifdef PORT_APP
		port_app_output_begin();
		int result = port_voice_device_write(port_voice_server_out.stream, samples, BLOCK);
		port_app_output_end();
		if (result < 0)
#else
		if (port_voice_device_write(port_voice_server_out.stream, samples, BLOCK) < 0)
#endif
			break;
	}
	return NULL;
}

/* called with the lock held; the thread waits for it at its first block */
static int server_open(struct port_voice_server *server, int record, const char *what, void *(*thread)(void *))
{
	server->stream = port_voice_device_open(record, what);
	if (!server->stream)
		return 0;
	server->stop = 0;
	server->running = !pthread_create(&server->thread, NULL, thread, NULL);
	if (server->running)
		return 1;
	port_voice_device_close(server->stream);
	server->stream = NULL;
	return 0;
}

/* called with the lock not held: the thread may need it to finish */
static void server_close(struct port_voice_server *server)
{
	if (server->running)
	{
		__atomic_store_n(&server->stop, 1, __ATOMIC_RELEASE);
		pthread_join(server->thread, NULL);
		port_voice_device_close(server->stream);
		server->stream = NULL;
		server->running = 0;
	}
}

/* ---- the settings ---- */

static char *port_voice_names[2];                     /* as they were read last */
static enum port_voice_sound_kind port_voice_in_kind;
static int port_voice_sound_on;

static int same_name(const char *a, const char *b)
{
	return a == b || (a && b && !strcmp(a, b));
}

/* the two words for the host's own sound */
static int host_name(const char *name)
{
	return !strcmp(name, "host") || !strcmp(name, "pulse");
}

/* what the end of the program leaves: a whole file */
static void port_voice_sound_end(void)
{
#ifdef PORT_APP
	server_close(&port_voice_server_in);
	server_close(&port_voice_server_out);
	file_microphone_close();
#endif
	if (!pthread_mutex_trylock(&port_voice_sound_lock))
	{
		file_earpiece_close();
		port_voice_out_kind = port_voice_out_kind == port_voice_sound_file ? port_voice_sound_none : port_voice_out_kind;
		pthread_mutex_unlock(&port_voice_sound_lock);
	}
}

static char *copy_name(const char *name)
{
	return name ? strdup(name) : NULL;
}

int port_voice_sound_settings(void)
{
	static int ending;
	const char *in = getenv("PORT_ONLINE_HEADSET_MICROPHONE"), *out = getenv("PORT_ONLINE_HEADSET_EARPIECE");
	if (in && !*in)
		in = NULL;
	if (out && !*out)
		out = NULL;
	if (same_name(in, port_voice_names[0]) && same_name(out, port_voice_names[1]))
		return port_voice_sound_on;
	server_close(&port_voice_server_in);
	server_close(&port_voice_server_out);
	pthread_mutex_lock(&port_voice_sound_lock);
	file_microphone_close();
	file_earpiece_close();
	free(port_voice_names[0]);
	free(port_voice_names[1]);
	port_voice_names[0] = copy_name(in);
	port_voice_names[1] = copy_name(out);
	microphone_start();
	memset(port_voice_sound_ears, 0, sizeof(port_voice_sound_ears));
	port_voice_in_kind = port_voice_sound_none;
	port_voice_out_kind = port_voice_sound_none;
	if (in && host_name(in))
	{
		if (server_open(&port_voice_server_in, 1, "Voice microphone", server_record_thread))
			port_voice_in_kind = port_voice_sound_server;
		else
			fputs("voice: the host has nothing to record from, the microphone is silent. See whether other programs can record here, "
				"and start the game again\n", stderr);
	}
	else if (in)
	{
		if (file_microphone_open(in))
			port_voice_in_kind = port_voice_sound_file;
		else
			fprintf(stderr, "voice: %s is not a 16-bit sound file of one channel at 8,000 samples a second, the microphone is silent. Name such a file "
				"in PORT_ONLINE_HEADSET_MICROPHONE, or host for the PC's own\n", in);
	}
	if (out && host_name(out))
	{
		if (server_open(&port_voice_server_out, 0, "Voice", server_play_thread))
			port_voice_out_kind = port_voice_sound_server;
		else
			fputs("voice: the host has nothing to play on, the earpiece is silent. See whether other programs play sound here, and "
				"start the game again\n", stderr);
	}
	else if (out)
	{
		if (file_earpiece_open(out))
			port_voice_out_kind = port_voice_sound_file;
		else
			fprintf(stderr, "voice: %s cannot be written, the earpiece is silent. Name another file in PORT_ONLINE_HEADSET_EARPIECE, "
				"or host for the PC's own sound\n", out);
	}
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
	if (port_voice_microphone.speaking && port_voice_microphone.count)
	{
		short *block = port_voice_microphone.block[port_voice_microphone.first];
		if (mask && (mask[0] >= 0.0f || mask[1] >= 0.0f))
			port_voice_mask_block(&port_voice_microphone.mask, mask[0], mask[1], block, block);
		port_voice_encode(&port_voice_microphone.encoder, block, frame);
		microphone_drop();
		given = 1;
	}
	pthread_mutex_unlock(&port_voice_sound_lock);
	return given;
}

void port_voice_sound_play(unsigned int k, const unsigned char *frame)
{
	struct port_voice_ear *ear;
	if (k >= EARS)
		return;
	pthread_mutex_lock(&port_voice_sound_lock);
	ear = &port_voice_sound_ears[k];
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
			ear_block(ear, frame);
	}
	if (port_voice_out_kind == port_voice_sound_file)
		file_earpiece_run(port_net_milliseconds());
	pthread_mutex_unlock(&port_voice_sound_lock);
}

int port_voice_sound_left(unsigned int k)
{
	int left = -1;
	if (k >= EARS)
		return -1;
	pthread_mutex_lock(&port_voice_sound_lock);
	if (port_voice_out_kind != port_voice_sound_none && port_voice_sound_ears[k].playing)
		left = port_voice_sound_ears[k].count * BLOCK_MILLISECONDS;
	pthread_mutex_unlock(&port_voice_sound_lock);
	return left;
}

#else

/* an empty file is not valid C; the port stays offline */
typedef int port_online_voice_sound_offline;

#endif
