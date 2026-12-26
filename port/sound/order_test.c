/* The device's start-up and shutdown order: for test.py's "device order" and
   "order in a wave file" (test_clock.py). The output opens with the device and
   closes with it, a device made again opens it again, and the end of the process
   closes one that was never released. "order" makes the device three times, on
   the real clock with the output that the environment names:

     1. the device, and a second reference to it that is given back at once and
        leaves the output as it is; a sound of 4 s, and the release after 0.5 s
        while it still plays; then 0.3 s with no device;
     2. a sound of 0.5 s played whole, and the release after 0.8 s;
     3. another sound of 4 s, and the program's end after 0.4 s, with the device
        never released.

   Every sample of the three sounds is known, so each device's frames can be
   checked in what the output took. It prints:

     THREADS WHEN COUNT    the process's threads before the first device, with
                           the first and with the third; "none" but on Linux
     OPEN DEVICE LIVE US   whether a host's output plays, and how long the call
                           that made the device took (under Wine the first loads
                           the wave library)
     EXTRA LIVE            whether it still plays without the second reference
     RELEASED DEVICE LIVE US
                           whether one still plays, and how long the release took
     SESSION DEVICE US     from the end of the call that made the device to its
                           release or the program's end. The device's clock starts
                           inside that call, once the output is open
     DONE                  as the program ends

   Times are in microseconds. It builds for Linux and, with the port's Windows
   command, for Windows. */
#include "checks.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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

/* Makes the device. MADE gets the time at which the call came back. */
static LPDIRECTSOUND make(unsigned number, uint64_t *made)
{
    LPDIRECTSOUND sound = NULL;
    uint64_t asked = port_monotonic_us();
    if (DirectSoundCreate(NULL, &sound, NULL) != S_OK || !sound) {
        printf("FAIL no device %u\n", number);
        exit(1);
    }
    *made = port_monotonic_us();
    printf("OPEN %u %d %llu\n", number, sound_output_live(), (unsigned long long)(*made - asked));
    return sound;
}

/* The game for MS milliseconds: a work call after each frame of 50. */
static void frames_for(unsigned ms)
{
    for (unsigned spent = 0; spent < ms; spent += 50) {
        test_pause_ms(ms - spent < 50 ? ms - spent : 50);
        DirectSoundDoWork();
    }
}

static void release(LPDIRECTSOUND sound, unsigned number, uint64_t made)
{
    uint64_t start = port_monotonic_us();
    IDirectSound_Release(sound);
    uint64_t end = port_monotonic_us();
    printf("RELEASED %u %d %llu\n", number, sound_output_live(), (unsigned long long)(end - start));
    printf("SESSION %u %llu\n", number, (unsigned long long)(start - made));
}

static int order(void)
{
    test_fill_pairs(first_sound, long_frames, first_left, first_right);
    test_fill_pairs(second_sound, short_frames, second_left, second_right);
    test_fill_pairs(third_sound, long_frames, third_left, third_right);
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
    test_pause_ms(300);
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
    printf("SESSION 3 %llu\n", (unsigned long long)(port_monotonic_us() - made));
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
