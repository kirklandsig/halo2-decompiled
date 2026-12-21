/* The device's start-up and shutdown order with a host output, for
   test.py: the output opens with the device and closes with it, a device
   made again opens it again, and the end of the process closes one that
   was never released. "order" makes the device three times on the real
   clock with the output the environment names:
     1. the device, a second reference to it taken and given back (the
        output stays as it is), a 4 s sound played and the device released
        0.5 s in, the sound still playing; then 0.3 s with no device;
     2. the device again, a 0.5 s sound played whole, the device released
        0.8 s in;
     3. the device a third time, another 4 s sound, and the program's end
        0.4 s in with the device never released.
   Every sample of the three sounds is known (test.py computes them the
   same way), so each device's stream can be checked sample for sample
   in what the output took. Prints, for test.py: THREADS (the process's
   threads before the first device, with the first and with the third,
   on Linux; "none" elsewhere), OPEN (each device's number, whether a
   host output plays and how long the creation call took in
   microseconds: under Wine the first opens the wave library), EXTRA
   (whether it still plays after the second reference was given back),
   RELEASED (the device's number, whether an output still plays, and how
   long the release took in microseconds), SESSION (each device's number
   and its time from the creation call's return to the release or to the
   end, in microseconds: the device's clock starts inside that call,
   after the output has opened), then DONE as the program ends. It
   builds for Linux and, with the port's Windows command, for Windows. */
#define _GNU_SOURCE
#include "checks.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef __linux__
#include <dirent.h>
#endif

ENTRY(DirectSoundCreate, 12);
ENTRY(DirectSoundCreateBuffer, 8);
ENTRY(DirectSoundDoWork, 0);
ENTRY(IDirectSoundBuffer_SetBufferData, 12);
ENTRY(IDirectSoundBuffer_Play, 16);
ENTRY(IDirectSoundBuffer_Release, 4);
ENTRY(IDirectSound_Release, 4);

enum { rate = sound_output_rate, long_frames = 4 * rate, short_frames = rate / 2 };

/* The three sounds: every sample known and none zero. */
static int16_t first_left(unsigned i) { return (int16_t)(1500 + (i * 6007u) % 18000u); }
static int16_t first_right(unsigned i) { return (int16_t)-(int)(1500 + (i * 92821u) % 14000u); }
static int16_t second_left(unsigned i) { return (int16_t)-(int)(2500 + (i * 4099u) % 13000u); }
static int16_t second_right(unsigned i) { return (int16_t)(2500 + (i * 77003u) % 11000u); }
static int16_t third_left(unsigned i) { return (int16_t)(3500 + (i * 52361u) % 8000u); }
static int16_t third_right(unsigned i) { return (int16_t)(3500 + (i * 81019u) % 9000u); }

static int16_t first_sound[2 * long_frames], second_sound[2 * short_frames], third_sound[2 * long_frames];

static void fill(int16_t *out, unsigned frames, int16_t (*left)(unsigned), int16_t (*right)(unsigned))
{
    for (unsigned i = 0; i < frames; ++i) {
        out[2 * i] = left(i);
        out[2 * i + 1] = right(i);
    }
}

static uint64_t monotonic_us(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint64_t)now.tv_sec * 1000000u + (unsigned long)(now.tv_nsec / 1000);
}

static void pause_ms(unsigned ms)
{
    struct timespec wait = {ms / 1000, (long)(ms % 1000) * 1000000};
    while (nanosleep(&wait, &wait))
        ;
}

/* The process's threads, or -1 where the host does not list them. */
static int threads(void)
{
#ifdef __linux__
    DIR *tasks = opendir("/proc/self/task");
    struct dirent *entry;
    int count = 0;
    while (tasks && (entry = readdir(tasks)))
        count += entry->d_name[0] != '.';
    if (tasks)
        closedir(tasks);
    return tasks ? count : -1;
#else
    return -1;
#endif
}

static void print_threads(const char *when)
{
    int count = threads();
    if (count < 0)
        printf("THREADS %s none\n", when);
    else
        printf("THREADS %s %d\n", when, count);
}

/* A buffer playing one of the sounds from its start, or NULL. */
static LPDIRECTSOUNDBUFFER play(int16_t *samples, unsigned frames)
{
    static WAVEFORMATEX format = {WAVE_FORMAT_PCM, 2, rate, 4 * rate, 4, 16, 0};
    DSBUFFERDESC desc = {sizeof(DSBUFFERDESC), 0, 0, &format, NULL, 0};
    LPDIRECTSOUNDBUFFER b = NULL;
    DirectSoundCreateBuffer(&desc, &b);
    if (b) {
        IDirectSoundBuffer_SetBufferData(b, samples, frames * 4);
        IDirectSoundBuffer_Play(b, 0, 0, 0);
    }
    return b;
}

/* The device, made; made is when its creation call returned. */
static LPDIRECTSOUND make(unsigned number, uint64_t *made)
{
    LPDIRECTSOUND sound = NULL;
    uint64_t asked = monotonic_us();
    if (DirectSoundCreate(NULL, &sound, NULL) != S_OK || !sound) {
        printf("FAIL no device %u\n", number);
        exit(1);
    }
    *made = monotonic_us();
    printf("OPEN %u %d %llu\n", number, sound_output_live(), (unsigned long long)(*made - asked));
    return sound;
}

/* The game's work call once a frame, frames of 50 ms, for a while. */
static void frames_for(unsigned ms)
{
    for (unsigned spent = 0; spent < ms; spent += 50) {
        pause_ms(ms - spent < 50 ? ms - spent : 50);
        DirectSoundDoWork();
    }
}

static void release(LPDIRECTSOUND sound, unsigned number, uint64_t made)
{
    uint64_t start = monotonic_us();
    IDirectSound_Release(sound);
    uint64_t end = monotonic_us();
    printf("RELEASED %u %d %llu\n", number, sound_output_live(), (unsigned long long)(end - start));
    printf("SESSION %u %llu\n", number, (unsigned long long)(start - made));
}

static int order(void)
{
    fill(first_sound, long_frames, first_left, first_right);
    fill(second_sound, short_frames, second_left, second_right);
    fill(third_sound, long_frames, third_left, third_right);
    print_threads("before");
    /* 1: the device, a second reference to it, a sound cut by the release */
    uint64_t made;
    LPDIRECTSOUND sound = make(1, &made), extra = NULL;
    print_threads("first");
    if (DirectSoundCreate(NULL, &extra, NULL) != S_OK || extra != sound) {
        printf("FAIL no second reference\n");
        return 1;
    }
    IDirectSound_Release(extra);
    printf("EXTRA %d\n", sound_output_live());
    if (!play(first_sound, long_frames)) {
        printf("FAIL no buffer 1\n");
        return 1;
    }
    frames_for(500);
    release(sound, 1, made);
    pause_ms(300);
    /* 2: the device again, a sound played whole */
    sound = make(2, &made);
    LPDIRECTSOUNDBUFFER b = play(second_sound, short_frames);
    if (!b) {
        printf("FAIL no buffer 2\n");
        return 1;
    }
    frames_for(800);
    IDirectSoundBuffer_Release(b);
    release(sound, 2, made);
    /* 3: the device a third time, never released: the program's end
       closes it */
    sound = make(3, &made);
    print_threads("third");
    if (!play(third_sound, long_frames)) {
        printf("FAIL no buffer 3\n");
        return 1;
    }
    frames_for(400);
    printf("SESSION 3 %llu\n", (unsigned long long)(monotonic_us() - made));
    return 0;
}

int main(int argc, char **argv)
{
    if (argc != 2 || strcmp(argv[1], "order")) {
        printf("usage: order_test order\n");
        return 2;
    }
    int code = order();
    printf("DONE\n");
    fflush(stdout);
    return code;
}
