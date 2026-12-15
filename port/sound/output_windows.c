/* Optional stereo playback on a Windows host through the wave calls of the
   system's multimedia library, loaded at run time. Windows only. */
#ifdef _WIN32
#include "host_output.h"
#include <dlfcn.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* The library's calls are standard calls that answer 0 when they worked. */
#define WAVE_CALL __stdcall

/* A block of samples as the calls take it (32 bytes): the samples and
   their size, a recorded size and a word of the caller's (both unused
   here), the state the system sets, a repeat count, and two links of the
   system's own. */
struct wave_block {
    char *samples;
    uint32_t size, recorded;
    uintptr_t caller;
    uint32_t state, repeats;
    struct wave_block *link;
    uintptr_t system;
};
/* Plain samples, as the open call reads them: their kind, channels, rate,
   bytes a second, bytes a frame, bits a sample and a trailing size that
   plain samples leave at zero. */
struct wave_shape {
    uint16_t kind, channels;
    uint32_t rate, bytes_per_second;
    uint16_t frame_bytes, bits, trailing;
};
/* Plain samples are kind 1; the state's lowest bit says the system is done
   with a block; the device number of all ones takes the system's default
   device; no notice is kind 0. */
enum { wave_plain = 1, wave_done = 1, wave_no_notice = 0 };
#define WAVE_DEFAULT_DEVICE 0xffffffffu

/* Five blocks of ten milliseconds go round, so the system holds at most
   50 ms ahead and a write waits at most that long. A block the system has
   not given back two seconds later means the device has stopped. */
enum { wave_blocks = 5, wave_patience_ms = 2000 };

static void *library;
static void *device;
static unsigned (WAVE_CALL *open_device)(void **, unsigned, const struct wave_shape *, uintptr_t, uintptr_t,
                                         uint32_t);
static unsigned (WAVE_CALL *prepare)(void *, struct wave_block *, unsigned);
static unsigned (WAVE_CALL *unprepare)(void *, struct wave_block *, unsigned);
static unsigned (WAVE_CALL *submit)(void *, struct wave_block *, unsigned);
static unsigned (WAVE_CALL *stop_device)(void *);
static unsigned (WAVE_CALL *close_device)(void *);

static struct wave_block blocks[wave_blocks];
static int16_t samples[wave_blocks][2 * sound_host_period];
static int handed[wave_blocks]; /* with the system and not yet taken back */
static unsigned next;
static int started;

/* The system writes the state from a thread of its own. */
static int finished(const struct wave_block *block)
{
    return (*(const volatile uint32_t *)&block->state & wave_done) != 0;
}

/* Takes a block back once the system is done with it, looking every
   millisecond; 0 when the patience runs out first. */
static int take_back(unsigned index)
{
    const struct timespec pause = {0, 1000000};
    for (unsigned waited = 0; handed[index] && !finished(&blocks[index]); ++waited) {
        if (waited >= wave_patience_ms)
            return 0;
        nanosleep(&pause, NULL);
    }
    if (handed[index]) {
        unprepare(device, &blocks[index], sizeof(blocks[index]));
        handed[index] = 0;
    }
    return 1;
}

static int wave_play(const int16_t *stereo, unsigned frames)
{
    struct wave_block *block = &blocks[next];
    if (!take_back(next))
        return 0;
    /* Every block handed over has played: the device ran dry before this one. */
    if (started) {
        int playing = 0;
        for (unsigned i = 0; i < wave_blocks; ++i)
            playing |= handed[i] && !finished(&blocks[i]);
        if (!playing)
            sound_host_underrun();
    }
    memcpy(samples[next], stereo, frames * 2 * sizeof(*stereo));
    memset(block, 0, sizeof(*block));
    block->samples = (char *)samples[next];
    block->size = frames * 2 * sizeof(*stereo);
    if (prepare(device, block, sizeof(*block)))
        return 0;
    if (submit(device, block, sizeof(*block))) {
        unprepare(device, block, sizeof(*block));
        return 0;
    }
    handed[next] = 1;
    started = 1;
    next = (next + 1) % wave_blocks;
    return 1;
}

/* After a run that played, the blocks still out are waited for in their
   order; then the device gives back whatever it holds and is closed. */
static void wave_finish(int played)
{
    for (unsigned i = 0; played && i < wave_blocks; ++i)
        played = take_back((next + i) % wave_blocks);
    stop_device(device);
    for (unsigned i = 0; i < wave_blocks; ++i)
        if (handed[i]) {
            unprepare(device, &blocks[i], sizeof(blocks[i]));
            handed[i] = 0;
        }
    close_device(device);
    device = NULL;
    dlclose(library);
    library = NULL;
}

/* HALO2_PORT_SOUND_WINDOWS_LIBRARY names another library with the same
   calls to load in its place (the sound test's stand-in). */
const struct sound_sink *sound_windows_open(void)
{
    static const struct sound_host host = {"windows", wave_play, wave_finish, 0};
    const char *path = getenv("HALO2_PORT_SOUND_WINDOWS_LIBRARY");
    library = dlopen(path && *path ? path : "winmm.dll", RTLD_NOW | RTLD_LOCAL);
    if (!library)
        return NULL;
    open_device = dlsym(library, "waveOutOpen");
    prepare = dlsym(library, "waveOutPrepareHeader");
    unprepare = dlsym(library, "waveOutUnprepareHeader");
    submit = dlsym(library, "waveOutWrite");
    stop_device = dlsym(library, "waveOutReset");
    close_device = dlsym(library, "waveOutClose");
    const struct wave_shape shape = {wave_plain, 2, sound_output_rate, sound_output_rate * 4, 4, 16, 0};
    device = NULL;
    if (open_device && prepare && unprepare && submit && stop_device && close_device &&
        !open_device(&device, WAVE_DEFAULT_DEVICE, &shape, 0, 0, wave_no_notice) && device) {
        memset(handed, 0, sizeof(handed));
        next = 0;
        started = 0;
        return sound_host_start(&host);
    }
    dlclose(library);
    library = NULL;
    return NULL;
}

#endif
