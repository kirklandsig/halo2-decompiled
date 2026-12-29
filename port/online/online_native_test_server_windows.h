/* port: This file stands in for the wave devices in the Windows multimedia
   library. It provides the 13 calls that voice_sound_windows.c makes and
   the pause and restart calls that port/sound also uses. One copy can serve
   the headset and the game's sound output at the same time.
   Start with wave_open. wave_hand_over queues a block. Each device runs
   wave_thread to mark blocks done when their time comes, as Windows does.
   See wave_gone for tests of devices that disappear or hang.
   Only online_native_test_server.c includes this file. It explains the settings. */
#ifndef PORT_ONLINE_ONLINE_NATIVE_TEST_SERVER_WINDOWS_H
#define PORT_ONLINE_ONLINE_NATIVE_TEST_SERVER_WINDOWS_H

/* Keep the stand-in's Windows layouts and values independent so it can
   catch a mismatch in the caller's declarations in port/runtime/host_wave.h. */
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

#define WAVE_DEFAULT_DEVICE 0xffffffffu
#define WAVE_PLAIN 1                   /* uncompressed integer samples */
#define WAVE_DONE 0x1
#define WAVE_PREPARED 0x2
#define WAVE_IN_QUEUE 0x10
#define WAVE_ROOM 16                   /* the blocks a device holds at most */
/* the blocks that the headset keeps out (voice_sound_windows.c): all of them, or 60 ms to play */
#define WAVE_HEADSET_RECORDS 4
#define WAVE_HEADSET_PLAYS 3

struct wave_device
{
	FILE *file;
	int recording;
	unsigned long rate;                    /* samples of every channel a second */
	unsigned long step;                    /* bytes of one sample of every channel */
	long long start;                       /* by the streams' clock */
	unsigned long samples;                 /* recorded or played so far, by the blocks done */
	struct wave_block *waiting[WAVE_ROOM]; /* the blocks handed over, the oldest first */
	int count;
	int paused;                            /* the clock stands still from paused_at */
	long long paused_at;
	unsigned long pauses, taken;           /* for the log: pauses, and bytes handed over */
	int number;                            /* in the process's count of devices */
	int stuck, left;                       /* it hung (wave_hangs); its user has tried to close it since */
	pthread_mutex_t lock;
	pthread_t thread;
	volatile int stop;
};

/* The library's own reasons for a failure. A call returns 0 when it worked, one
   of these, or 1 for any other refusal. */
enum { WAVE_NO_DEVICE = 2, WAVE_NO_DRIVER = 6, WAVE_STILL_PLAYING = 33 };

/* PORT_TEST_WAVE_GONE simulates two device failures. Either setting prevents
   new devices from opening.
   - "refuse" makes an open device reject the next block.
   - "stuck" makes an open device keep its blocks and fail to reset.
     The caller cannot unprepare a block the device holds or close the device
     while it holds blocks. Once the caller tries to close it and the setting
     clears, the device writes to those blocks and marks them done. This late
     write exposes a caller that frees the blocks too soon. */
enum { wave_there, wave_refuses, wave_stuck };

static int wave_gone(void)
{
	const char *how = getenv("PORT_TEST_WAVE_GONE");
	return !how || !*how ? wave_there : !strcmp(how, "stuck") ? wave_stuck : wave_refuses;
}

/* Returns 1 when the device hangs, 0 when not. A device begins to hang when this
   is called while PORT_TEST_WAVE_GONE is "stuck", and stays so for good. */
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

/* the samples due by the device's clock since it began, less the time
   it stood paused */
static unsigned long wave_due(const struct wave_device *device)
{
	return (unsigned long)(((device->paused ? device->paused_at : stand_in_time()) - device->start) *
		(long long)device->rate / 1000000000);
}

/* Returns true when the device is running and its clock has reached the
   end of the oldest queued block. The caller must hold the device lock. */
static int wave_next_is_due(const struct wave_device *device)
{
	return device->count && !device->paused &&
		device->samples + device->waiting[0]->length / device->step <= wave_due(device);
}

/* whether the headset has every block back and handed over again, and none of them is due */
static int wave_waits(void *stream)
{
	struct wave_device *device = (struct wave_device *)stream;
	int waits;
	pthread_mutex_lock(&device->lock);
	waits = device->count == (device->recording ? WAVE_HEADSET_RECORDS : WAVE_HEADSET_PLAYS) && !wave_next_is_due(device);
	pthread_mutex_unlock(&device->lock);
	return waits;
}

/* Mark a returned block done without losing its prepared flag. */
static void wave_mark_done(struct wave_block *block)
{
	block->flags = (block->flags & ~(unsigned long)WAVE_IN_QUEUE) | WAVE_DONE;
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
	wave_mark_done(block);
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
				wave_mark_done(block);
			}
		}
		while (!device->stuck && wave_next_is_due(device))
			wave_give_back(device);
		pthread_mutex_unlock(&device->lock);
		nanosleep(&pause, NULL);
	}
	return NULL;
}

/* Opens a stand-in device and starts its thread. Returns 0 with the device in *out,
   WAVE_NO_DEVICE while PORT_TEST_WAVE_GONE is set, or 1 for any other refusal.
   It takes only the default device and plain 16-bit samples: the headset's form from
   and to the headset's files, other accepted forms played to the sound output's.
   The recording clock starts here; waveInStart does nothing. */
static unsigned int wave_open(void **out, unsigned int which, const struct wave_format *format, int recording)
{
	const char *name;
	struct wave_device *device;
	if (!out || which != WAVE_DEFAULT_DEVICE || !format || format->kind != WAVE_PLAIN || format->bits != 16 ||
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
		fseek(device->file, SOUND_FILE_HEADER, SEEK_SET);
	device->recording = recording;
	device->rate = format->rate;
	device->step = format->step;
	device->start = stand_in_time();
	pthread_mutex_init(&device->lock, NULL);
	if (pthread_create(&device->thread, NULL, wave_thread, device))
	{
		fclose(device->file);
		free(device);
		return 1;
	}
	device->number = stand_in_number();
	wave_log("opened", device);
	stand_in_listed(device, wave_waits);
	*out = device;
	return 0;
}

/* a block made ready to be handed over, or let go again; not while it is out */
static unsigned int wave_prepare(struct wave_block *block, unsigned int size, int on)
{
	if (!block || size != sizeof(*block) || (block->flags & WAVE_IN_QUEUE))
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
		!(block->flags & WAVE_PREPARED) || (block->flags & WAVE_IN_QUEUE))
		return 1;
	if (wave_gone() == wave_refuses)
		return WAVE_NO_DRIVER;
	pthread_mutex_lock(&device->lock);
	if (device->count < WAVE_ROOM && (recording || fwrite(block->data, 1, block->length, device->file) == block->length))
	{
		if (!recording)
			fflush(device->file);
		device->taken += block->length;
		block->flags = (block->flags & ~(unsigned long)WAVE_DONE) | WAVE_IN_QUEUE;
		device->waiting[device->count++] = block;
		result = 0;
	}
	pthread_mutex_unlock(&device->lock);
	return result;
}

/* every block given back at once unless the device has hung */
static unsigned int wave_reset(struct wave_device *device)
{
	if (!device)
		return 1;
	if (wave_hangs(device))
		return WAVE_NO_DRIVER;
	pthread_mutex_lock(&device->lock);
	while (device->count)
		wave_mark_done(device->waiting[--device->count]);
	pthread_mutex_unlock(&device->lock);
	return 0;
}

/* the sound output's pause and restart: a paused device finishes no block, and its
   clock stands still meanwhile */
static unsigned int wave_pause(struct wave_device *device, int pause)
{
	if (!device || device->recording)
		return 1;
	pthread_mutex_lock(&device->lock);
	if (pause && !device->paused)
	{
		device->paused_at = stand_in_time();
		device->paused = 1;
		device->pauses++;
	}
	else if (!pause && device->paused)
	{
		device->start += stand_in_time() - device->paused_at;
		device->paused = 0;
	}
	pthread_mutex_unlock(&device->lock);
	return 0;
}

/* Ends the device's thread, closes its file and frees it. Returns 0. Only a device
   without blocks can be closed. With blocks left it stays open, and the result is 1,
   or WAVE_STILL_PLAYING for a device that hung, which is marked as left (wave_gone). */
static unsigned int wave_close(struct wave_device *device)
{
	if (device && wave_hangs(device) && device->count)
	{
		device->left = 1;
		return WAVE_STILL_PLAYING;
	}
	if (!device || device->count)
		return 1;
	stand_in_listed(device, NULL);
	device->stop = 1;
	pthread_join(device->thread, NULL);
	wave_log("closed", device);
	fclose(device->file);
	free(device);
	return 0;
}

/* Opens the stand-in's recording device. This and the other wave calls, including
   the output's pause and restart, have the test's own names. build_test_windows.py
   exports each under the system library's name for it. */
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

#endif
