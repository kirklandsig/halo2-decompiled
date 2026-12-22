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
     makes, and the drain port/sound's pulse.c makes as well.
   - On Windows it stands in for the multimedia library's wave devices
     (the 13 calls voice_sound_windows.c makes): build_test.py builds it
     as a library of its own name, which the test's run names in
     PORT_ONLINE_HEADSET_LIBRARY. A thread marks each block as done when
     its time has come, as the system does.
   - On Windows it also takes the sound device's output (port/sound's
     output_windows.c: its six playing calls and the pause and restart,
     16-bit samples of one or two channels at any rate), so that one copy
     of this library can serve the sound output and the headset of one
     program at once (system_link_game_test.py --host-sound names it in
     both settings). A paused device's clock stands still.
   - On Windows its devices can go away as real ones do, while
     PORT_TEST_WAVE_GONE is set (online_windows_test.c sets and clears it
     as it goes): "refuse", the headset pulled out: no device opens, and an
     open one refuses the next block; "stuck", a driver that hangs: no
     device opens, no block comes back, and the reset, the unprepare and
     the close fail. The blocks a stuck device kept are written to and
     marked as done once the setting is cleared, long after its user let it
     go: a user that had freed them shows it.
   - On both hosts, a playing stream of any other form than the
     headset's (the sound output's: port/sound's pulse.c on a POSIX host,
     output_windows.c on Windows) writes what it gets to the file
     PORT_TEST_SERVER_PLAYED, with no header. With PORT_TEST_SERVER_LOG
     set, every stream or device opened in the process is numbered by one
     count and listed in that file, a line at its open and one at its
     close, so the file shows which users one copy of the library
     served.
   - On a POSIX host (round 263) the stream calls run on the threads
     voice_sound.c starts, so here a test sees what such a thread has for
     a fault's report. With PORT_TEST_SERVER_STACKS naming a file, each
     stream adds a line to it at its first read or write: the size of the
     alternate signal stack its calling thread has then (0 for none). With
     PORT_TEST_SERVER_OVERFLOW set to "recording" or "playing", a stream
     of that kind runs its calling thread's stack out at its first read
     or write, so a run can show how a stack overflow on that thread ends
     the program. */
#ifdef PORT_ONLINE_NATIVE

#ifndef _WIN32
#define _GNU_SOURCE
#endif
#include <pthread.h>
#ifndef _WIN32
#include <signal.h>
#endif
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ---- both hosts: one count of the streams or devices opened in the
   process, and their log (PORT_TEST_SERVER_LOG) ---- */

static pthread_mutex_t stand_in_count_lock = PTHREAD_MUTEX_INITIALIZER;
static int stand_in_opened;

static int stand_in_number(void)
{
	int number;
	pthread_mutex_lock(&stand_in_count_lock);
	number = ++stand_in_opened;
	pthread_mutex_unlock(&stand_in_count_lock);
	return number;
}

/* one line: the number, opened or closed, the kind, the form, the bytes
   handed over and the pauses */
static void stand_in_log(int number, const char *what, int recording, unsigned long rate, unsigned long step,
	unsigned long taken, unsigned long pauses)
{
	const char *name = getenv("PORT_TEST_SERVER_LOG");
	FILE *log;
	if (!name || !*name)
		return;
	pthread_mutex_lock(&stand_in_count_lock);
	log = fopen(name, "a");
	if (log)
	{
		fprintf(log, "device %d %s: %s, %lu a second, %lu channel%s, %lu bytes, %lu pauses\n", number, what,
			recording ? "recording" : "playing", rate, step / 2, step == 2 ? "" : "s", taken, pauses);
		fclose(log);
	}
	pthread_mutex_unlock(&stand_in_count_lock);
}

/* the file a stream of this form reads or writes: the headset's form
   (8,000 a second, one channel) the headset's files, any other the sound
   output's (playing only); NULL when the form is not one of those or the
   file is not named */
static const char *stand_in_file(int recording, unsigned long rate, unsigned long channels)
{
	const char *name;
	int headset = channels == 1 && rate == 8000;
	if (channels < 1 || channels > 2 || rate < 8000 || rate > 192000 || (!headset && recording))
		return NULL;
	name = getenv(recording ? "PORT_TEST_SERVER_SPOKEN" : headset ? "PORT_TEST_SERVER_HEARD" : "PORT_TEST_SERVER_PLAYED");
	return name && *name ? name : NULL;
}

#ifndef _WIN32

struct format { int format; uint32_t rate; uint8_t channels; };
struct pa_simple
{
	FILE *file;
	int recording;
	struct timespec start;
	unsigned long samples;             /* of every channel, read or written so far */
	unsigned long rate, step;          /* samples a second, bytes of one sample of every channel */
	unsigned long taken;               /* bytes written, for the log */
	int number;
	int looked;                        /* its calling thread's stack has been looked at */
};

/* a function that calls itself, with frames of over 1,000 bytes, until
   its thread's stack is gone (the sum after the call keeps each frame) */
static volatile int stand_in_never;
static char *volatile stand_in_frame;

static int stand_in_deeper(int depth)
{
	char frame[1000];
	frame[0] = (char)depth;
	frame[999] = (char)(depth >> 8);
	stand_in_frame = frame;
	if (stand_in_never)
		return 0;
	return stand_in_deeper(depth + 1) + stand_in_frame[0] + frame[999];
}

/* at a stream's first read or write, on the thread that makes it: the
   line for PORT_TEST_SERVER_STACKS, then PORT_TEST_SERVER_OVERFLOW's end
   of the thread's stack (the top of the file) */
static void stand_in_thread_stack(struct pa_simple *stream)
{
	const char *name = getenv("PORT_TEST_SERVER_STACKS"), *overflow = getenv("PORT_TEST_SERVER_OVERFLOW");
	const char *kind = stream->recording ? "recording" : "playing";
	if (stream->looked)
		return;
	stream->looked = 1;
	if (name && *name)
	{
		stack_t now;
		unsigned long bytes = 0;
		FILE *file;
		if (sigaltstack(NULL, &now) == 0 && !(now.ss_flags & SS_DISABLE))
			bytes = (unsigned long)now.ss_size;
		pthread_mutex_lock(&stand_in_count_lock);
		file = fopen(name, "a");
		if (file)
		{
			fprintf(file, "stream %d %s: alternate signal stack %lu bytes\n", stream->number, kind, bytes);
			fclose(file);
		}
		pthread_mutex_unlock(&stand_in_count_lock);
	}
	if (overflow && !strcmp(overflow, kind))
		stand_in_never = stand_in_deeper(0);
}

struct pa_simple *pa_simple_new(const char *server, const char *name, int direction, const char *device,
	const char *stream_name, const struct format *format, const void *map, const void *buffer, int *error)
{
	const char *file;
	struct pa_simple *stream;
	(void)server; (void)device; (void)map; (void)buffer; (void)error;
	/* 16-bit little-endian samples: the headset's 8,000 a second of one
	   channel, or the sound output's form */
	if (!name || !stream_name || (direction != 1 && direction != 2) || format->format != 3)
		return NULL;
	file = stand_in_file(direction == 2, format->rate, format->channels);
	if (!file)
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
	stream->rate = format->rate;
	stream->step = 2 * (unsigned long)format->channels;
	clock_gettime(CLOCK_MONOTONIC, &stream->start);
	stream->number = stand_in_number();
	stand_in_log(stream->number, "opened", stream->recording, stream->rate, stream->step, 0, 0);
	return stream;
}

void pa_simple_free(struct pa_simple *stream)
{
	stand_in_log(stream->number, "closed", stream->recording, stream->rate, stream->step, stream->taken, 0);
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
		due = (unsigned long)(((long long)(now.tv_sec - stream->start.tv_sec) * 1000000000 +
			(now.tv_nsec - stream->start.tv_nsec)) * (long long)stream->rate / 1000000000);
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
	stand_in_thread_stack(stream);
	stream->samples += bytes / stream->step;
	keep_pace(stream, 0);
	got = fread(data, 1, bytes, stream->file);
	memset((char *)data + got, 0, bytes - got);
	return 0;
}

int pa_simple_write(struct pa_simple *stream, const void *data, size_t bytes, int *error)
{
	(void)error;
	if (!stream->recording)
		stand_in_thread_stack(stream);
	if (stream->recording || fwrite(data, 1, bytes, stream->file) != bytes)
		return -1;
	fflush(stream->file);
	stream->samples += bytes / stream->step;
	stream->taken += bytes;
	/* a device holds 60 ms ahead */
	keep_pace(stream, stream->rate * 60 / 1000);
	return 0;
}

/* the sound output's drain: until what was written has played */
int pa_simple_drain(struct pa_simple *stream, int *error)
{
	(void)error;
	if (stream->recording)
		return -1;
	keep_pace(stream, 0);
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
	unsigned long rate;                    /* samples of every channel a second */
	unsigned long step;                    /* bytes of one sample of every channel */
	struct timespec start;
	unsigned long samples;                 /* recorded or played so far, by the blocks done */
	struct wave_block *waiting[WAVE_ROOM]; /* the blocks handed over, the oldest first */
	int count;
	int paused;                            /* the clock stands still from paused_at */
	struct timespec paused_at;
	unsigned long pauses, taken;           /* for the log: pauses, and bytes handed over */
	int number;                            /* in the process's count of devices */
	int stuck, left;                       /* it hung (wave_gone), and its user let it go so */
	pthread_mutex_t lock;
	pthread_t thread;
	volatile int stop;
};

/* what the test has made of the devices now (PORT_TEST_WAVE_GONE) */
enum { wave_there, wave_refuses, wave_stuck };
enum { WAVE_NO_DEVICE = 2, WAVE_NO_DRIVER = 6, WAVE_STILL_PLAYING = 33 };

static int wave_gone(void)
{
	const char *how = getenv("PORT_TEST_WAVE_GONE");
	return !how || !*how ? wave_there : !strcmp(how, "stuck") ? wave_stuck : wave_refuses;
}

/* a device that hung stays so for good */
static int wave_hangs(struct wave_device *device)
{
	if (wave_gone() == wave_stuck)
		device->stuck = 1;
	return device->stuck;
}

static void wave_log(const char *text, const struct wave_device *device)
{
	stand_in_log(device->number, text, device->recording, device->rate, device->step, device->taken, device->pauses);
}

static long long wave_nanoseconds(const struct timespec *from, const struct timespec *to)
{
	return (long long)(to->tv_sec - from->tv_sec) * 1000000000 + (to->tv_nsec - from->tv_nsec);
}

/* the samples the device has got through since it began, less the time
   it stood paused */
static unsigned long wave_due(const struct wave_device *device)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (unsigned long)(wave_nanoseconds(&device->start, device->paused ? &device->paused_at : &now) *
		(long long)device->rate / 1000000000);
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
	device->samples += block->length / device->step;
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
		if (wave_hangs(device) && device->left && wave_gone() != wave_stuck)
		{
			/* the late end of a device that hung */
			while (device->count)
			{
				struct wave_block *block = device->waiting[--device->count];
				memset(block->data, 0x5a, block->length);
				block->flags = (block->flags & ~(unsigned long)WAVE_OUT) | WAVE_DONE;
			}
		}
		while (!device->stuck && device->count && !device->paused &&
			device->samples + device->waiting[0]->length / device->step <= wave_due(device))
			wave_give_back(device);
		pthread_mutex_unlock(&device->lock);
		nanosleep(&pause, NULL);
	}
	return NULL;
}

static unsigned int wave_open(void **out, unsigned int which, const struct wave_format *format, int recording)
{
	const char *name;
	struct wave_device *device;
	/* the default device and plain 16-bit samples: the headset's form (8,000
	   a second, one channel) from the headset's files, and any other form
	   of one or two channels (the sound output's) played to its own */
	if (!out || which != 0xffffffffu || !format || format->kind != 1 || format->bits != 16 ||
		format->step != 2 * format->channels || format->bytes_a_second != format->rate * format->step)
		return 1;
	if (wave_gone())
		return WAVE_NO_DEVICE;
	name = stand_in_file(recording, format->rate, format->channels);
	if (!name)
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
	device->rate = format->rate;
	device->step = format->step;
	clock_gettime(CLOCK_MONOTONIC, &device->start);
	pthread_mutex_init(&device->lock, NULL);
	if (pthread_create(&device->thread, NULL, wave_thread, device))
	{
		fclose(device->file);
		free(device);
		return 1;
	}
	device->number = stand_in_number();
	wave_log("opened", device);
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
	if (wave_gone() == wave_refuses)
		return WAVE_NO_DRIVER;
	pthread_mutex_lock(&device->lock);
	if (device->count < WAVE_ROOM && (recording || fwrite(block->data, 1, block->length, device->file) == block->length))
	{
		if (!recording)
			fflush(device->file);
		device->taken += block->length;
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
	if (wave_hangs(device))
		return WAVE_NO_DRIVER;
	pthread_mutex_lock(&device->lock);
	while (device->count)
	{
		device->waiting[--device->count]->flags &= ~(unsigned long)WAVE_OUT;
		device->waiting[device->count]->flags |= WAVE_DONE;
	}
	pthread_mutex_unlock(&device->lock);
	return 0;
}

/* the sound output's pause and restart: a paused device finishes no
   block, and its clock goes on from where it stopped */
static unsigned int wave_pause(struct wave_device *device, int pause)
{
	if (!device || device->recording)
		return 1;
	pthread_mutex_lock(&device->lock);
	if (pause && !device->paused)
	{
		clock_gettime(CLOCK_MONOTONIC, &device->paused_at);
		device->paused = 1;
		device->pauses++;
	}
	else if (!pause && device->paused)
	{
		struct timespec now;
		long long stood;
		clock_gettime(CLOCK_MONOTONIC, &now);
		stood = wave_nanoseconds(&device->paused_at, &now) + device->start.tv_nsec;
		device->start.tv_sec += (time_t)(stood / 1000000000);
		device->start.tv_nsec = (long)(stood % 1000000000);
		device->paused = 0;
	}
	pthread_mutex_unlock(&device->lock);
	return 0;
}

static unsigned int wave_close(struct wave_device *device)
{
	if (device && wave_hangs(device) && device->count)
	{
		device->left = 1;
		return WAVE_STILL_PLAYING;
	}
	if (!device || device->count)
		return 1;
	device->stop = 1;
	pthread_join(device->thread, NULL);
	wave_log("closed", device);
	fclose(device->file);
	free(device);
	return 0;
}

/* the 13 calls, and the output's pause and restart, under the test's own
   names; build_test.py exports each under the system library's name for it */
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

unsigned int __stdcall port_test_wave_out_pause(void *device)
{
	return wave_pause((struct wave_device *)device, 1);
}

unsigned int __stdcall port_test_wave_out_restart(void *device)
{
	return wave_pause((struct wave_device *)device, 0);
}

#endif /* each host's library */

#else

/* an empty file is not valid C */
typedef int port_online_native_test_server_offline;

#endif
