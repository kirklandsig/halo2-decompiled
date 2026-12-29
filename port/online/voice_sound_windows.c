/* port: This file records and plays headset sound on Windows through
   the multimedia library's wave calls to the system's default devices
   (voice_sound.h, "the host's own sound"). voice_sound.c has the headset
   itself. voice_sound_posix.c handles the devices on a POSIX desktop.

   Start with port_voice_device_read or port_voice_device_write to follow
   one block of sound. Both use wave_try_open to get the first device
   and to replace one that fails.

   The runtime's host layer loads the library and finds its calls
   (port_host_wave_calls, port/runtime/host_wave.h; the sound device's output
   shares them). If the loader cannot find the library, the headset cannot
   use the system's sound devices.
   No Windows header is used. */

#if defined(PORT_ONLINE_NATIVE) && defined(_WIN32)

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "online_host.h"
#include "voice_codec.h"
#include "voice_sound.h"
#include "../runtime/host_settings.h"
#include "../runtime/host_wave.h"

/* ---- the wave calls: each gives 0 when it worked ---- */

static const struct port_wave_calls *wave;

/* Returns 1 if the wave library supplies both recording and playback calls.
   voice_sound.c holds the headset's lock while opening devices, so only one thread does this at a time. */
static int wave_library(void)
{
	const struct port_wave_calls *calls;
	if (wave)
		return 1;
	calls = port_host_wave_calls(port_setting("PORT_ONLINE_HEADSET_LIBRARY"));
	if (!calls || !calls->input || !calls->output)
		return 0;
	wave = calls;
	return 1;
}

/* ---- a device ----
   It is a few blocks of 20 ms that go round. To record, every block is handed to
   the system, which fills them in turn and marks each as done. A read waits for
   the next one's mark, takes its samples and hands the block back. To play, a
   write copies its samples into the next block and hands it over; with three
   blocks out it waits until the oldest one has left the system's queue. The
   flags that tell both are looked at every
   2 ms: the system would call a function instead, but from a thread of its own in
   which little is allowed, and a wait object needs calls whose names the game has
   too.

   A device that gives no mark for two seconds has failed, and one that is pulled
   out refuses its next block. The headset's thread outlives both: it lets the
   device go and asks for the system's default one again every two seconds, since a
   player pulls a headset out and puts it back, or plugs one in after the game has
   started. The blocks that a failed device does not give back stay the system's:
   they are not freed. */

#define BLOCK PORT_VOICE_CODEC_SAMPLES
#define BLOCK_MILLISECONDS PORT_VOICE_FRAME_MILLISECONDS
#define RECORD_BLOCKS 4
#define PLAY_BLOCKS 3                  /* 60 ms ahead */
#define WAVE_BLOCKS (RECORD_BLOCKS > PLAY_BLOCKS ? RECORD_BLOCKS : PLAY_BLOCKS)
#define WAVE_PATIENCE 2000             /* milliseconds without a mark before a device has failed */
#define WAVE_POLL_MS 2                 /* time between checks of a block's flags */
#define WAVE_LOOK 50                   /* the most one look counts for: a PC's sleep is not patience used */
#define WAVE_AGAIN 2000                /* milliseconds from one try for a device to the next */
#define WAVE_MAX_DELAY_BLOCKS 10       /* reset the clock beyond this delay while the device is missing */

/* what the system works on: the opened device and its blocks */
struct wave_stream
{
	void *device;
	int next;                          /* the block read or written next */
	struct port_wave_block blocks[WAVE_BLOCKS];
	short samples[WAVE_BLOCKS][BLOCK];
};

struct port_voice_device
{
	int record;
	struct wave_stream *stream;        /* NULL while there is no device */
	int tried;                         /* one has been asked for */
	unsigned int asked;                /* when the device was last asked for or lost */
	unsigned int due;                  /* with none: when the next block's time is over */
	int told;                          /* port_voice_device_tell's */
};

/* the system sets a block's flags from a thread of its own */
static unsigned long wave_flags(const struct port_wave_block *block)
{
	return ((const volatile struct port_wave_block *)block)->flags;
}

static void wave_pause(int milliseconds)
{
	struct timespec pause = { 0, 0 };
	pause.tv_nsec = (long)milliseconds * 1000000;
	nanosleep(&pause, NULL);
}

/* Waits for the masked flags to equal wanted. Returns 0 on a match
   or -1 after WAVE_PATIENCE milliseconds of waiting. Each check counts
   at most WAVE_LOOK milliseconds so a sleeping PC does not use up
   the timeout. */
static int wave_wait(const struct port_wave_block *block, unsigned long mask, unsigned long wanted)
{
	unsigned int waited = 0, before = port_net_milliseconds();
	while ((wave_flags(block) & mask) != wanted)
	{
		unsigned int now;
		if (waited >= WAVE_PATIENCE)
			return -1;
		wave_pause(WAVE_POLL_MS);
		now = port_net_milliseconds();
		waited += now - before < WAVE_LOOK ? now - before : WAVE_LOOK;
		before = now;
	}
	return 0;
}

/* Asks for all the blocks back at once, releases each prepared block
   and tries to close the device. If a block times out or the close fails,
   the whole stream stays allocated. The system may still write to a
   block it keeps. */
static void wave_stream_close(struct wave_stream *stream, int record)
{
	int i, kept = 0;
	if (record)
		wave->in_reset(stream->device);
	else
		wave->out_reset(stream->device);
	for (i = 0; i < WAVE_BLOCKS; i++)
	{
		struct port_wave_block *block = &stream->blocks[i];
		if (!(wave_flags(block) & PORT_WAVE_PREPARED))
			continue;
		/* after one block times out, no more are waited for */
		if ((wave_flags(block) & PORT_WAVE_IN_QUEUE) && (kept || wave_wait(block, PORT_WAVE_IN_QUEUE, 0)))
			kept = 1;
		if (record)
			wave->in_unprepare(stream->device, block, sizeof(*block));
		else
			wave->out_unprepare(stream->device, block, sizeof(*block));
	}
	if ((record ? wave->in_close : wave->out_close)(stream->device))
		kept = 1;
	if (!kept)
		free(stream);
}

/* the system's default device, NULL when none opens now */
static struct wave_stream *wave_stream_open(int record)
{
	struct port_wave_format format;
	struct wave_stream *stream = (struct wave_stream *)calloc(1, sizeof(*stream));
	int i, failed = 0;
	if (!stream)
		return NULL;
	memset(&format, 0, sizeof(format));
	format.kind = PORT_WAVE_PLAIN;
	format.channels = 1;
	format.rate = PORT_VOICE_CODEC_RATE;
	format.step = sizeof(short);
	format.bytes_a_second = format.rate * format.step;
	format.bits = 16;
	if ((record ? wave->in_open : wave->out_open)(&stream->device, PORT_WAVE_DEFAULT_DEVICE, &format, 0, 0, 0) ||
		!stream->device)
	{
		free(stream);
		return NULL;
	}
	for (i = 0; i < WAVE_BLOCKS; i++)
	{
		stream->blocks[i].data = (char *)stream->samples[i];
		stream->blocks[i].length = sizeof(stream->samples[i]);
	}
	if (record)
	{
		/* every block out to be filled, and the recording begun */
		for (i = 0; i < RECORD_BLOCKS && !failed; i++)
			failed = wave->in_prepare(stream->device, &stream->blocks[i], sizeof(stream->blocks[i])) ||
				wave->in_add(stream->device, &stream->blocks[i], sizeof(stream->blocks[i]));
		if (failed || wave->in_start(stream->device))
		{
			wave_stream_close(stream, record);
			return NULL;
		}
	}
	return stream;
}

/* the device failed: it is let go, and asked for again from time to time */
static void wave_lost(struct port_voice_device *device)
{
	wave_stream_close(device->stream, device->record);
	device->stream = NULL;
	device->asked = device->due = port_net_milliseconds();
	port_voice_device_tell(device->record, port_voice_device_lost, &device->told);
}

/* Tries to open the device when due and returns 1 on success. Otherwise
   it waits until the next block is due, if necessary, and returns 0.
   The headset's own thread asks, the first time too: a wireless headset
   that changes over to its microphone holds the open up for seconds, and the
   game's thread must not wait for that. After a loss the first ask is two seconds
   later, as between any two */
static int wave_try_open(struct port_voice_device *device)
{
	unsigned int now = port_net_milliseconds();
	if (!device->tried || now - device->asked >= WAVE_AGAIN)
	{
		int first = !device->tried;
		device->tried = 1;
		device->asked = now;
		device->stream = wave_stream_open(device->record);
		if (first && !device->stream)
			port_voice_device_tell(device->record, port_voice_device_missing, &device->told);
		else if (!first && device->stream)
			port_voice_device_tell(device->record, port_voice_device_back, &device->told);
		if (device->stream)
			return 1;
		now = port_net_milliseconds();
	}
	/* the blocks keep their pace, unless this thread was held far longer */
	device->due += BLOCK_MILLISECONDS;
	if ((int)(device->due - now) < -WAVE_MAX_DELAY_BLOCKS * BLOCK_MILLISECONDS)
		device->due = now;
	while ((int)(device->due - now) > 0)
	{
		wave_pause((int)(device->due - now));
		now = port_net_milliseconds();
	}
	return 0;
}

/* Allocates the headset's recording or playback device. The first block
   tries to open the system's default device through wave_try_open. */
struct port_voice_device *port_voice_device_open(int record, const char *what)
{
	struct port_voice_device *device;
	(void)what;                        /* the wave devices take no name */
	if (!wave_library())
		return NULL;
	device = (struct port_voice_device *)calloc(1, sizeof(*device));
	if (!device)
		return NULL;
	device->record = record;
	device->due = port_net_milliseconds();
	return device;
}

int port_voice_device_read(struct port_voice_device *device, short *samples, int count)
{
	struct wave_stream *stream;
	struct port_wave_block *block;
	unsigned long recorded;
	if (!device->record || count != BLOCK)
		return -1;
	if (device->stream || wave_try_open(device))
	{
		stream = device->stream;
		block = &stream->blocks[stream->next];
		if (!wave_wait(block, PORT_WAVE_DONE, PORT_WAVE_DONE))
		{
			recorded = block->recorded > sizeof(stream->samples[0]) ? sizeof(stream->samples[0]) : block->recorded;
			memset(samples, 0, sizeof(stream->samples[0]));
			memcpy(samples, stream->samples[stream->next], recorded);
			/* a device that is gone gives its blocks back with nothing in
			   them, and refuses to take them again */
			if (!wave->in_add(stream->device, block, sizeof(*block)))
			{
				stream->next = (stream->next + 1) % RECORD_BLOCKS;
				return 0;
			}
		}
		wave_lost(device);
	}
	port_voice_quiet_room(samples, BLOCK);
	return 0;
}

int port_voice_device_write(struct port_voice_device *device, const short *samples, int count)
{
	struct wave_stream *stream;
	struct port_wave_block *block;
	if (device->record || count != BLOCK)
		return -1;
	if (!device->stream && !wave_try_open(device))
		return 0;
	stream = device->stream;
	block = &stream->blocks[stream->next];
	/* A block that was handed over is free once it has left the system's
	   queue. One that was never handed over is free at once. */
	if (!wave_wait(block, PORT_WAVE_IN_QUEUE, 0))
	{
		memcpy(stream->samples[stream->next], samples, sizeof(stream->samples[0]));
		if (((wave_flags(block) & PORT_WAVE_PREPARED) || !wave->out_prepare(stream->device, block, sizeof(*block))) &&
			!wave->out_write(stream->device, block, sizeof(*block)))
		{
			stream->next = (stream->next + 1) % PLAY_BLOCKS;
			return 0;
		}
	}
	wave_lost(device);
	return 0;
}

void port_voice_device_close(struct port_voice_device *device)
{
	if (device->stream)
		wave_stream_close(device->stream, device->record);
	free(device);
}

#else

/* an empty file is not valid C; this host's devices are elsewhere, or the
   port stays offline */
typedef int port_online_voice_sound_windows_none;

#endif
