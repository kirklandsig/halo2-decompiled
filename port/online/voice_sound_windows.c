/* port: the sound headset's devices on a Windows host (voice_sound.h's
   last four calls; voice_sound.c has the headset itself and the device of
   a POSIX desktop): the system's default microphone and its default
   output, through the wave calls of the system's multimedia library.

   A device here is a few blocks of 20 ms that go round. To record, every
   block is handed to the system, which fills them in turn and marks each
   as done; a read waits for the next one's mark, takes its samples and
   hands the block back. To play, a write copies its samples into the next
   block and hands it over; with three blocks out (60 ms) it waits for the
   oldest one's mark. The marks are looked at every 2 ms: the system would
   call a function instead, but from a thread of its own in which little
   is allowed, and a wait object needs calls whose names the game has too.
   A device that gives no mark for two seconds has failed, and one that is
   pulled out refuses its next block. The headset's thread must outlive
   both (a player pulls a headset out and puts it back, or plugs one in
   after the game has started), so a device lost is let go, and the system's
   default one is asked for again every two seconds. Until it opens, a write
   takes as long as its samples would and drops them, and a read gives
   blocks as loud as the headset takes a quiet room to be (voice_sound.c),
   which are never sent: silence itself would teach it a quieter room, and
   the real one would then count as speech. The blocks of a device that does
   not give them back stay the system's: they are not freed.

   The library is loaded at run time and its calls found by name by the
   runtime's host layer (port_host_wave_calls in port/runtime/host_wave.h,
   which the sound device's output shares; a library is loaded once and
   kept), so a host without it has a silent headset and nothing else is
   lost. PORT_ONLINE_HEADSET_LIBRARY names another library with the same
   calls to load in its place (a test's). The calls' forms are the host
   layer's; no Windows header is used.

   Built only for Windows, and only when PORT_ONLINE_NATIVE is defined. */

#if defined(PORT_ONLINE_NATIVE) && defined(_WIN32)

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "online_host.h"
#include "voice_codec.h"
#include "voice_sound.h"
#include "../runtime/host_wave.h"

/* ---- the multimedia library's wave calls, from the runtime's host
   layer: each 0 when it worked ---- */

static const struct port_wave_calls *wave;

/* called with the headset's lock held (voice_sound.c opens its devices
   so), so one thread at a time; both sets of calls are needed */
static int wave_library(void)
{
	const struct port_wave_calls *calls;
	if (wave)
		return 1;
	calls = port_host_wave_calls(getenv("PORT_ONLINE_HEADSET_LIBRARY"));
	if (!calls || !calls->input || !calls->output)
		return 0;
	wave = calls;
	return 1;
}

/* ---- a device ---- */

#define BLOCK PORT_VOICE_CODEC_SAMPLES
#define RECORD_BLOCKS 4
#define PLAY_BLOCKS 3                  /* 60 ms ahead */
#define WAVE_BLOCKS 4
#define WAVE_PATIENCE 2000             /* milliseconds without a mark before a device has failed */
#define WAVE_LOOK 50                   /* the most one look counts for: a PC's sleep is not patience used */
#define WAVE_AGAIN 2000                /* milliseconds from one try for a device to the next */
#define WAVE_BLOCK_TIME (BLOCK * 1000 / PORT_VOICE_CODEC_RATE)
#define WAVE_QUIET 31                  /* about 30 decibels, voice_sound.c's first idea of a room */
#define WAVE_SAID_MOST 8               /* the lines said of devices that come and go, each kind */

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
	unsigned int asked;                /* when one was last asked for */
	unsigned int due;                  /* with none: when the next block's time is over */
	int said;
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

/* waits until the block's flags, under the mask, are as wanted; 0, or -1
   when they are not after the patience */
static int wave_wait(const struct port_wave_block *block, unsigned long mask, unsigned long wanted)
{
	unsigned int waited = 0, before = port_net_milliseconds();
	while ((wave_flags(block) & mask) != wanted)
	{
		unsigned int now;
		if (waited >= WAVE_PATIENCE)
			return -1;
		wave_pause(2);
		now = port_net_milliseconds();
		waited += now - before < WAVE_LOOK ? now - before : WAVE_LOOK;
		before = now;
	}
	return 0;
}

/* every block asked back at once and let go, and the device closed. A
   block the system still has after that is its to write to, so the stream
   is then left to it */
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
		/* the patience is one for all of them */
		if ((wave_flags(block) & PORT_WAVE_OUT) && (kept || wave_wait(block, PORT_WAVE_OUT, 0)))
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
	format.kind = 1;
	format.channels = 1;
	format.rate = PORT_VOICE_CODEC_RATE;
	format.bytes_a_second = PORT_VOICE_CODEC_RATE * 2;
	format.step = 2;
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

static void wave_say(struct port_voice_device *device, const char *what)
{
	if (device->said < WAVE_SAID_MOST)
		fprintf(stderr, "voice: %s%s%s\n", device->record ? "the microphone" : "the earpiece", what,
			device->said + 1 == WAVE_SAID_MOST ? " (more of this is not said)" : "");
	device->said++;
}

/* the device failed: it is let go, and asked for again from time to time */
static void wave_lost(struct port_voice_device *device)
{
	wave_stream_close(device->stream, device->record);
	device->stream = NULL;
	device->asked = device->due = port_net_milliseconds();
	wave_say(device, "'s sound device stopped, looking for one every two seconds");
}

/* the time of one block without a device; 1 when a device is there after
   it. The first ask after a loss comes with the time between two */
static int wave_none(struct port_voice_device *device)
{
	unsigned int now = port_net_milliseconds();
	if (now - device->asked >= WAVE_AGAIN)
	{
		device->asked = now;
		device->stream = wave_stream_open(device->record);
		if (device->stream)
		{
			wave_say(device, " has a sound device again");
			return 1;
		}
		now = port_net_milliseconds();
	}
	/* the blocks keep their pace, unless this thread was held far longer */
	device->due += WAVE_BLOCK_TIME;
	if ((int)(device->due - now) < -10 * WAVE_BLOCK_TIME)
		device->due = now;
	while ((int)(device->due - now) > 0)
	{
		wave_pause((int)(device->due - now));
		now = port_net_milliseconds();
	}
	return 0;
}

/* NULL only when the library or one of its calls is missing: with no
   device to open now, one is looked for from here on */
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
	device->stream = wave_stream_open(record);
	device->asked = device->due = port_net_milliseconds();
	if (!device->stream)
		wave_say(device, " has no sound device now, looking for one every two seconds: plug it in, or switch it on");
	return device;
}

int port_voice_device_read(struct port_voice_device *device, short *samples, int count)
{
	struct wave_stream *stream = device->stream;
	struct port_wave_block *block;
	unsigned long recorded;
	int i;
	if (!device->record || count != BLOCK)
		return -1;
	if (stream || wave_none(device))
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
	for (i = 0; i < BLOCK; i++)
		samples[i] = (short)(i & 1 ? WAVE_QUIET : -WAVE_QUIET);
	return 0;
}

int port_voice_device_write(struct port_voice_device *device, const short *samples, int count)
{
	struct wave_stream *stream = device->stream;
	struct port_wave_block *block;
	if (device->record || count != BLOCK)
		return -1;
	if (!stream && !wave_none(device))
		return 0;
	stream = device->stream;
	block = &stream->blocks[stream->next];
	/* a block that was handed over comes back with the mark */
	if (!wave_wait(block, PORT_WAVE_OUT, 0))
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
