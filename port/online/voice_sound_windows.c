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
   A device that gives no mark for two seconds has failed: the read or the
   write says so, and the headset's thread ends.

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

struct port_voice_device
{
	void *device;
	int record;
	int next;                          /* the block read or written next */
	struct port_wave_block blocks[WAVE_BLOCKS];
	short samples[WAVE_BLOCKS][BLOCK];
};

/* the system sets a block's flags from a thread of its own */
static unsigned long wave_flags(const struct port_wave_block *block)
{
	return ((const volatile struct port_wave_block *)block)->flags;
}

/* waits until the block's flags, under the mask, are as wanted; 0, or -1
   when they are not after the patience */
static int wave_wait(const struct port_wave_block *block, unsigned long mask, unsigned long wanted)
{
	int waited;
	for (waited = 0; (wave_flags(block) & mask) != wanted; waited += 2)
	{
		struct timespec pause = { 0, 2000000 };
		if (waited >= WAVE_PATIENCE)
			return -1;
		nanosleep(&pause, NULL);
	}
	return 0;
}

struct port_voice_device *port_voice_device_open(int record, const char *what)
{
	struct port_wave_format format;
	struct port_voice_device *device;
	int i;
	(void)what;                        /* the wave devices take no name */
	if (!wave_library())
		return NULL;
	device = (struct port_voice_device *)calloc(1, sizeof(*device));
	if (!device)
		return NULL;
	memset(&format, 0, sizeof(format));
	format.kind = 1;
	format.channels = 1;
	format.rate = PORT_VOICE_CODEC_RATE;
	format.bytes_a_second = PORT_VOICE_CODEC_RATE * 2;
	format.step = 2;
	format.bits = 16;
	device->record = record;
	if ((record ? wave->in_open : wave->out_open)(&device->device, PORT_WAVE_DEFAULT_DEVICE, &format, 0, 0, 0) ||
		!device->device)
	{
		free(device);
		return NULL;
	}
	for (i = 0; i < WAVE_BLOCKS; i++)
	{
		device->blocks[i].data = (char *)device->samples[i];
		device->blocks[i].length = sizeof(device->samples[i]);
	}
	if (record)
	{
		/* every block out to be filled, and the recording begun */
		int failed = 0;
		for (i = 0; i < RECORD_BLOCKS && !failed; i++)
			failed = wave->in_prepare(device->device, &device->blocks[i], sizeof(device->blocks[i])) ||
				wave->in_add(device->device, &device->blocks[i], sizeof(device->blocks[i]));
		if (failed || wave->in_start(device->device))
		{
			port_voice_device_close(device);
			return NULL;
		}
	}
	return device;
}

int port_voice_device_read(struct port_voice_device *device, short *samples, int count)
{
	struct port_wave_block *block = &device->blocks[device->next];
	unsigned long recorded;
	if (!device->record || count != BLOCK || wave_wait(block, PORT_WAVE_DONE, PORT_WAVE_DONE))
		return -1;
	recorded = block->recorded > sizeof(device->samples[0]) ? sizeof(device->samples[0]) : block->recorded;
	memset(samples, 0, sizeof(device->samples[0]));
	memcpy(samples, device->samples[device->next], recorded);
	if (wave->in_add(device->device, block, sizeof(*block)))
		return -1;
	device->next = (device->next + 1) % RECORD_BLOCKS;
	return 0;
}

int port_voice_device_write(struct port_voice_device *device, const short *samples, int count)
{
	struct port_wave_block *block = &device->blocks[device->next];
	/* a block that was handed over comes back with the mark */
	if (device->record || count != BLOCK || wave_wait(block, PORT_WAVE_OUT, 0))
		return -1;
	memcpy(device->samples[device->next], samples, sizeof(device->samples[0]));
	if (!(wave_flags(block) & PORT_WAVE_PREPARED) && wave->out_prepare(device->device, block, sizeof(*block)))
		return -1;
	if (wave->out_write(device->device, block, sizeof(*block)))
		return -1;
	device->next = (device->next + 1) % PLAY_BLOCKS;
	return 0;
}

void port_voice_device_close(struct port_voice_device *device)
{
	int i;
	/* the system gives every block back at once, then each is let go */
	if (device->record)
		wave->in_reset(device->device);
	else
		wave->out_reset(device->device);
	for (i = 0; i < WAVE_BLOCKS; i++)
	{
		if (!(wave_flags(&device->blocks[i]) & PORT_WAVE_PREPARED))
			continue;
		wave_wait(&device->blocks[i], PORT_WAVE_OUT, 0);
		if (device->record)
			wave->in_unprepare(device->device, &device->blocks[i], sizeof(device->blocks[i]));
		else
			wave->out_unprepare(device->device, &device->blocks[i], sizeof(device->blocks[i]));
	}
	if (device->record)
		wave->in_close(device->device);
	else
		wave->out_close(device->device);
	free(device);
}

#else

/* an empty file is not valid C; this host's devices are elsewhere, or the
   port stays offline */
typedef int port_online_voice_sound_windows_none;

#endif
