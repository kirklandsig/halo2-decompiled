/* port: a stand-in for the host's sound library, for the sound headset's
   test (online_native_test.cpp), so the test never touches a real
   microphone or loudspeaker. A recording stream gives the sound file
   PORT_TEST_SERVER_SPOKEN once, then silence; a playing stream writes
   what it gets to the file PORT_TEST_SERVER_HEARD, with no header; both
   keep the pace of a real device. Without those settings there is no
   sound (a stream cannot be made).
   - On a POSIX host it stands in for the sound server's library:
     build_test.py builds it as libpulse-simple.so.0 and the test runs
     with it in front of the host's. It takes the four calls voice_sound.c
     makes.
   - On Windows it stands in for the multimedia library's wave devices
     (the 13 calls voice_sound_windows.c makes): build_test.py builds it
     as a library of its own name, which the test's run names in
     PORT_ONLINE_HEADSET_LIBRARY. A thread marks each block as done when
     its time has come, as the system does. */
#ifdef PORT_ONLINE_NATIVE

#ifndef _WIN32
#define _GNU_SOURCE
#else
#include <pthread.h>
#endif
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifndef _WIN32

struct format { int format; uint32_t rate; uint8_t channels; };
struct pa_simple { FILE *file; int recording; struct timespec start; unsigned long samples; };

struct pa_simple *pa_simple_new(const char *server, const char *name, int direction, const char *device,
	const char *stream_name, const struct format *format, const void *map, const void *buffer, int *error)
{
	const char *file = getenv(direction == 2 ? "PORT_TEST_SERVER_SPOKEN" : "PORT_TEST_SERVER_HEARD");
	struct pa_simple *stream;
	(void)server; (void)device; (void)map; (void)buffer; (void)error;
	/* 16-bit little-endian samples, 8,000 a second, one channel */
	if (!file || !name || !stream_name || (direction != 1 && direction != 2) || format->format != 3 ||
		format->rate != 8000 || format->channels != 1)
		return NULL;
	stream = (struct pa_simple *)calloc(1, sizeof(*stream));
	stream->file = fopen(file, direction == 2 ? "rb" : "wb");
	if (!stream->file)
	{
		free(stream);
		return NULL;
	}
	if (direction == 2)
		fseek(stream->file, 44, SEEK_SET);
	stream->recording = direction == 2;
	clock_gettime(CLOCK_MONOTONIC, &stream->start);
	return stream;
}

void pa_simple_free(struct pa_simple *stream)
{
	fclose(stream->file);
	free(stream);
}

/* until the stream's clock has reached the samples handled, less those a
   device would hold */
static void keep_pace(struct pa_simple *stream, unsigned long ahead)
{
	for (;;)
	{
		struct timespec now, pause = { 0, 2000000 };
		unsigned long due;
		clock_gettime(CLOCK_MONOTONIC, &now);
		due = (unsigned long)((now.tv_sec - stream->start.tv_sec) * 8000 + (now.tv_nsec - stream->start.tv_nsec) / 125000);
		if (stream->samples <= due + ahead)
			return;
		nanosleep(&pause, NULL);
	}
}

int pa_simple_read(struct pa_simple *stream, void *data, size_t bytes, int *error)
{
	size_t got;
	(void)error;
	if (!stream->recording)
		return -1;
	stream->samples += bytes / 2;
	keep_pace(stream, 0);
	got = fread(data, 1, bytes, stream->file);
	memset((char *)data + got, 0, bytes - got);
	return 0;
}

int pa_simple_write(struct pa_simple *stream, const void *data, size_t bytes, int *error)
{
	(void)error;
	if (stream->recording || fwrite(data, 1, bytes, stream->file) != bytes)
		return -1;
	fflush(stream->file);
	stream->samples += bytes / 2;
	keep_pace(stream, 480);
	return 0;
}

#else /* _WIN32 */

/* the library's own layouts and flags (voice_sound_windows.c) */
struct wave_format
{
	unsigned short kind, channels;
	unsigned long rate, bytes_a_second;
	unsigned short step, bits, more;
};

struct wave_block
{
	char *data;
	unsigned long length, recorded;
	uintptr_t user;
	unsigned long flags, loops;
	struct wave_block *next;
	uintptr_t unused;
};

#define WAVE_DONE 0x1
#define WAVE_PREPARED 0x2
#define WAVE_OUT 0x10
#define WAVE_ROOM 16

struct wave_device
{
	FILE *file;
	int recording;
	struct timespec start;
	unsigned long samples;                 /* recorded or played so far, by the blocks done */
	struct wave_block *waiting[WAVE_ROOM]; /* the blocks handed over, the oldest first */
	int count;
	pthread_mutex_t lock;
	pthread_t thread;
	volatile int stop;
};

/* the samples a device at 8,000 a second has got through since it began */
static unsigned long wave_due(const struct wave_device *device)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (unsigned long)((now.tv_sec - device->start.tv_sec) * 8000 + (now.tv_nsec - device->start.tv_nsec) / 125000);
}

/* gives the oldest block back, as done; called with the lock held */
static void wave_give_back(struct wave_device *device)
{
	struct wave_block *block = device->waiting[0];
	int i;
	if (device->recording)
	{
		size_t got = fread(block->data, 1, block->length, device->file);
		memset(block->data + got, 0, block->length - got);
		block->recorded = block->length;
	}
	device->samples += block->length / 2;
	for (i = 1; i < device->count; i++)
		device->waiting[i - 1] = device->waiting[i];
	device->count--;
	block->flags = (block->flags & ~(unsigned long)WAVE_OUT) | WAVE_DONE;
}

/* the device's own thread: a block is done when the clock has passed its end */
static void *wave_thread(void *argument)
{
	struct wave_device *device = (struct wave_device *)argument;
	while (!device->stop)
	{
		struct timespec pause = { 0, 2000000 };
		pthread_mutex_lock(&device->lock);
		while (device->count && device->samples + device->waiting[0]->length / 2 <= wave_due(device))
			wave_give_back(device);
		pthread_mutex_unlock(&device->lock);
		nanosleep(&pause, NULL);
	}
	return NULL;
}

static unsigned int wave_open(void **out, unsigned int which, const struct wave_format *format, int recording)
{
	const char *name = getenv(recording ? "PORT_TEST_SERVER_SPOKEN" : "PORT_TEST_SERVER_HEARD");
	struct wave_device *device;
	/* the default device; plain 16-bit samples, 8,000 a second, one channel */
	if (!name || !out || which != 0xffffffffu || !format || format->kind != 1 || format->channels != 1 ||
		format->rate != 8000 || format->bytes_a_second != 16000 || format->step != 2 || format->bits != 16)
		return 1;
	device = (struct wave_device *)calloc(1, sizeof(*device));
	if (!device)
		return 1;
	device->file = fopen(name, recording ? "rb" : "wb");
	if (!device->file)
	{
		free(device);
		return 1;
	}
	if (recording)
		fseek(device->file, 44, SEEK_SET);
	device->recording = recording;
	clock_gettime(CLOCK_MONOTONIC, &device->start);
	pthread_mutex_init(&device->lock, NULL);
	if (pthread_create(&device->thread, NULL, wave_thread, device))
	{
		fclose(device->file);
		free(device);
		return 1;
	}
	*out = device;
	return 0;
}

static unsigned int wave_prepare(struct wave_block *block, unsigned int size, int on)
{
	if (!block || size != sizeof(*block) || (block->flags & WAVE_OUT))
		return 1;
	block->flags = on ? WAVE_PREPARED : 0;
	return 0;
}

/* a block handed over: to be filled, or (its samples written to the file
   at once) to be played */
static unsigned int wave_hand_over(struct wave_device *device, struct wave_block *block, unsigned int size, int recording)
{
	unsigned int result = 1;
	if (!device || device->recording != recording || !block || size != sizeof(*block) ||
		!(block->flags & WAVE_PREPARED) || (block->flags & WAVE_OUT))
		return 1;
	pthread_mutex_lock(&device->lock);
	if (device->count < WAVE_ROOM && (recording || fwrite(block->data, 1, block->length, device->file) == block->length))
	{
		if (!recording)
			fflush(device->file);
		block->flags = (block->flags & ~(unsigned long)WAVE_DONE) | WAVE_OUT;
		device->waiting[device->count++] = block;
		result = 0;
	}
	pthread_mutex_unlock(&device->lock);
	return result;
}

static unsigned int wave_reset(struct wave_device *device)
{
	if (!device)
		return 1;
	pthread_mutex_lock(&device->lock);
	while (device->count)
	{
		device->waiting[--device->count]->flags &= ~(unsigned long)WAVE_OUT;
		device->waiting[device->count]->flags |= WAVE_DONE;
	}
	pthread_mutex_unlock(&device->lock);
	return 0;
}

static unsigned int wave_close(struct wave_device *device)
{
	if (!device || device->count)
		return 1;
	device->stop = 1;
	pthread_join(device->thread, NULL);
	fclose(device->file);
	free(device);
	return 0;
}

/* the 13 calls, under the test's own names; build_test.py exports each
   under the system library's name for it */
unsigned int __stdcall port_test_wave_in_open(void **device, unsigned int which, const struct wave_format *format,
	uintptr_t notice, uintptr_t word, unsigned long flags)
{
	return notice || word || flags ? 1 : wave_open(device, which, format, 1);
}

unsigned int __stdcall port_test_wave_in_prepare(void *device, struct wave_block *block, unsigned int size)
{
	return device ? wave_prepare(block, size, 1) : 1;
}

unsigned int __stdcall port_test_wave_in_add(void *device, struct wave_block *block, unsigned int size)
{
	return wave_hand_over((struct wave_device *)device, block, size, 1);
}

unsigned int __stdcall port_test_wave_in_start(void *device)
{
	return device ? 0 : 1;
}

unsigned int __stdcall port_test_wave_in_reset(void *device)
{
	return wave_reset((struct wave_device *)device);
}

unsigned int __stdcall port_test_wave_in_unprepare(void *device, struct wave_block *block, unsigned int size)
{
	return device ? wave_prepare(block, size, 0) : 1;
}

unsigned int __stdcall port_test_wave_in_close(void *device)
{
	return wave_close((struct wave_device *)device);
}

unsigned int __stdcall port_test_wave_out_open(void **device, unsigned int which, const struct wave_format *format,
	uintptr_t notice, uintptr_t word, unsigned long flags)
{
	return notice || word || flags ? 1 : wave_open(device, which, format, 0);
}

unsigned int __stdcall port_test_wave_out_prepare(void *device, struct wave_block *block, unsigned int size)
{
	return device ? wave_prepare(block, size, 1) : 1;
}

unsigned int __stdcall port_test_wave_out_write(void *device, struct wave_block *block, unsigned int size)
{
	return wave_hand_over((struct wave_device *)device, block, size, 0);
}

unsigned int __stdcall port_test_wave_out_reset(void *device)
{
	return wave_reset((struct wave_device *)device);
}

unsigned int __stdcall port_test_wave_out_unprepare(void *device, struct wave_block *block, unsigned int size)
{
	return device ? wave_prepare(block, size, 0) : 1;
}

unsigned int __stdcall port_test_wave_out_close(void *device)
{
	return wave_close((struct wave_device *)device);
}

#endif /* each host's library */

#else

/* an empty file is not valid C */
typedef int port_online_native_test_server_offline;

#endif
