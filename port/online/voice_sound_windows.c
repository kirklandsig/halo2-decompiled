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

   The library is loaded at run time and its calls found by name (dlopen
   and dlsym of the runtime's host layer), as voice_sound.c loads the
   sound server's, so a host without it has a silent headset and nothing
   else is lost. PORT_ONLINE_HEADSET_LIBRARY names another library with
   the same calls to load in its place (a test's). Everything is declared
   here from the host's documented calls; no Windows header is used.

   Built only for Windows, and only when PORT_ONLINE_NATIVE is defined. */

#if defined(PORT_ONLINE_NATIVE) && defined(_WIN32)

#include <dlfcn.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "online_host.h"
#include "voice_codec.h"
#include "voice_sound.h"

/* ---- the multimedia library's wave calls: standard calls, each 0 when
   it worked ---- */

#define WAVE_CALL __stdcall

/* the sound's form: plain samples (1), the channels, the rate, the bytes
   a second, the bytes of one sample of every channel, the bits */
struct wave_format
{
	unsigned short kind, channels;
	unsigned long rate, bytes_a_second;
	unsigned short step, bits, more;
};

/* a block of sound as the library takes it: 32 bytes */
struct wave_block
{
	char *data;
	unsigned long length, recorded;
	uintptr_t user;
	unsigned long flags, loops;
	struct wave_block *next;
	uintptr_t unused;
};

#define WAVE_DONE 0x1                  /* the system is done with the block */
#define WAVE_PREPARED 0x2
#define WAVE_OUT 0x10                  /* the system has the block */
#define WAVE_DEFAULT 0xffffffffu       /* the default device */

static unsigned int (WAVE_CALL *wave_in_open)(void **device, unsigned int which, const struct wave_format *format,
	uintptr_t notice, uintptr_t word, unsigned long flags);
static unsigned int (WAVE_CALL *wave_in_prepare)(void *device, struct wave_block *block, unsigned int size);
static unsigned int (WAVE_CALL *wave_in_add)(void *device, struct wave_block *block, unsigned int size);
static unsigned int (WAVE_CALL *wave_in_start)(void *device);
static unsigned int (WAVE_CALL *wave_in_reset)(void *device);
static unsigned int (WAVE_CALL *wave_in_unprepare)(void *device, struct wave_block *block, unsigned int size);
static unsigned int (WAVE_CALL *wave_in_close)(void *device);
static unsigned int (WAVE_CALL *wave_out_open)(void **device, unsigned int which, const struct wave_format *format,
	uintptr_t notice, uintptr_t word, unsigned long flags);
static unsigned int (WAVE_CALL *wave_out_prepare)(void *device, struct wave_block *block, unsigned int size);
static unsigned int (WAVE_CALL *wave_out_write)(void *device, struct wave_block *block, unsigned int size);
static unsigned int (WAVE_CALL *wave_out_reset)(void *device);
static unsigned int (WAVE_CALL *wave_out_unprepare)(void *device, struct wave_block *block, unsigned int size);
static unsigned int (WAVE_CALL *wave_out_close)(void *device);

static const struct
{
	void *pointer;
	const char *name;
} wave_calls[] = {
	{ &wave_in_open, "waveInOpen" },
	{ &wave_in_prepare, "waveInPrepareHeader" },
	{ &wave_in_add, "waveInAddBuffer" },
	{ &wave_in_start, "waveInStart" },
	{ &wave_in_reset, "waveInReset" },
	{ &wave_in_unprepare, "waveInUnprepareHeader" },
	{ &wave_in_close, "waveInClose" },
	{ &wave_out_open, "waveOutOpen" },
	{ &wave_out_prepare, "waveOutPrepareHeader" },
	{ &wave_out_write, "waveOutWrite" },
	{ &wave_out_reset, "waveOutReset" },
	{ &wave_out_unprepare, "waveOutUnprepareHeader" },
	{ &wave_out_close, "waveOutClose" },
};

static void *wave_library_loaded;

/* called with the headset's lock held (voice_sound.c opens its devices
   so), so one thread at a time */
static int wave_library(void)
{
	const char *name = getenv("PORT_ONLINE_HEADSET_LIBRARY");
	unsigned int i;
	if (wave_library_loaded)
		return 1;
	wave_library_loaded = dlopen(name && *name ? name : "winmm.dll", RTLD_NOW | RTLD_LOCAL);
	if (!wave_library_loaded)
		return 0;
	for (i = 0; i < sizeof(wave_calls) / sizeof(wave_calls[0]); i++)
	{
		/* bytes, since C has no conversion from an object's pointer to a
		   function's */
		void *found = dlsym(wave_library_loaded, wave_calls[i].name);
		if (!found)
		{
			dlclose(wave_library_loaded);
			wave_library_loaded = NULL;
			return 0;
		}
		memcpy(wave_calls[i].pointer, &found, sizeof(found));
	}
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
	struct wave_block blocks[WAVE_BLOCKS];
	short samples[WAVE_BLOCKS][BLOCK];
};

/* the system sets a block's flags from a thread of its own */
static unsigned long wave_flags(const struct wave_block *block)
{
	return ((const volatile struct wave_block *)block)->flags;
}

/* waits until the block's flags, under the mask, are as wanted; 0, or -1
   when they are not after the patience */
static int wave_wait(const struct wave_block *block, unsigned long mask, unsigned long wanted)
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
	struct wave_format format;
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
	if ((record ? wave_in_open : wave_out_open)(&device->device, WAVE_DEFAULT, &format, 0, 0, 0) || !device->device)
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
			failed = wave_in_prepare(device->device, &device->blocks[i], sizeof(device->blocks[i])) ||
				wave_in_add(device->device, &device->blocks[i], sizeof(device->blocks[i]));
		if (failed || wave_in_start(device->device))
		{
			port_voice_device_close(device);
			return NULL;
		}
	}
	return device;
}

int port_voice_device_read(struct port_voice_device *device, short *samples, int count)
{
	struct wave_block *block = &device->blocks[device->next];
	unsigned long recorded;
	if (!device->record || count != BLOCK || wave_wait(block, WAVE_DONE, WAVE_DONE))
		return -1;
	recorded = block->recorded > sizeof(device->samples[0]) ? sizeof(device->samples[0]) : block->recorded;
	memset(samples, 0, sizeof(device->samples[0]));
	memcpy(samples, device->samples[device->next], recorded);
	if (wave_in_add(device->device, block, sizeof(*block)))
		return -1;
	device->next = (device->next + 1) % RECORD_BLOCKS;
	return 0;
}

int port_voice_device_write(struct port_voice_device *device, const short *samples, int count)
{
	struct wave_block *block = &device->blocks[device->next];
	/* a block that was handed over comes back with the mark */
	if (device->record || count != BLOCK || wave_wait(block, WAVE_OUT, 0))
		return -1;
	memcpy(device->samples[device->next], samples, sizeof(device->samples[0]));
	if (!(wave_flags(block) & WAVE_PREPARED) && wave_out_prepare(device->device, block, sizeof(*block)))
		return -1;
	if (wave_out_write(device->device, block, sizeof(*block)))
		return -1;
	device->next = (device->next + 1) % PLAY_BLOCKS;
	return 0;
}

void port_voice_device_close(struct port_voice_device *device)
{
	int i;
	/* the system gives every block back at once, then each is let go */
	if (device->record)
		wave_in_reset(device->device);
	else
		wave_out_reset(device->device);
	for (i = 0; i < WAVE_BLOCKS; i++)
	{
		if (!(wave_flags(&device->blocks[i]) & WAVE_PREPARED))
			continue;
		wave_wait(&device->blocks[i], WAVE_OUT, 0);
		if (device->record)
			wave_in_unprepare(device->device, &device->blocks[i], sizeof(device->blocks[i]));
		else
			wave_out_unprepare(device->device, &device->blocks[i], sizeof(device->blocks[i]));
	}
	if (device->record)
		wave_in_close(device->device);
	else
		wave_out_close(device->device);
	free(device);
}

#else

/* an empty file is not valid C; this host's devices are elsewhere, or the
   port stays offline */
typedef int port_online_voice_sound_windows_none;

#endif
