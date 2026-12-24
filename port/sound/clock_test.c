/* The device's own clock (mixer.c), for test.py: the game's sound brought
   by a game that calls the device only once a slow frame, as the game's
   main loop updates its sound once a frame. "play PAUSES" (milliseconds,
   at least four, comma separated) creates the device on the real clock
   with the output the environment names, plays a 2 s buffer at once,
   queues a stream of four 0.5 s packets after the second pause, plays a
   1 s buffer after the third, and makes the device's work call after each
   pause and no other call in between. Every sample of the three sounds is
   known (test.py computes them the same way), so the stream an output
   takes can be checked sample for sample. Prints, for test.py: LIVE (a
   host output is open), MOVED (the pauses over which the device rendered
   with no call of the game's), CALLBACKS (completions delivered before
   and after the work call that follows the stream's pause, and their
   order), WORK_US (the longest of the work calls after the pauses, in
   microseconds: without the clock each renders its whole pause),
   CLOCK_THREAD (on Linux, the device's clock thread's processor
   time in microseconds and its wakes, or "none"), CPU_US and WALL_US (the
   process's processor time, on Linux, and the run's length), then DONE.
   "rooms" (Linux) gives the device's two rooms (reverb.c), programmed as
   the game programs its two listener environments, 2 s of sound and then
   30 s of none, block by block as the mixer does, and prints ROOMS: the
   processor time a frame (ns) while sound goes in and over the last 10 s,
   the frames of the last 10 s that are not exactly zero, and the length
   of the exactly silent end in frames. A tail left to decay by itself goes on
   into the subnormal range and stays there, at many times the cost.
   "clock_test jump" plays a buffer round and round 23 times over and a 2 s
   sound once on the test clock, with the output the environment names, and
   has that clock jump eight hours between two work calls, as when the
   program was stopped or the machine slept: it prints JUMP, the frames the
   device rendered in the call after the jump, in the next one 10 ms later,
   the two sounds' status then (1: playing), and how long the call after
   the jump took in microseconds.
   It builds for Linux and, with the port's Windows command, for Windows. */
#define _GNU_SOURCE
#include "checks.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef __linux__
#include <dirent.h>
#include <sys/resource.h>
#endif

ENTRY(DirectSoundCreate, 12);
ENTRY(DirectSoundCreateBuffer, 8);
ENTRY(DirectSoundDoWork, 0);
ENTRY(IDirectSound_CreateSoundStream, 16);
ENTRY(IDirectSoundBuffer_SetBufferData, 12);
ENTRY(IDirectSoundBuffer_Play, 16);
ENTRY(IDirectSoundBuffer_GetStatus, 8);
ENTRY(IDirectSoundBuffer_Release, 4);
ENTRY(IDirectSound_Release, 4);

/* The stream's calls, in the slots the game's compiled callers use. */
struct stream_calls {
    void *unused0;
    void (METHOD *release)(LPDIRECTSOUNDSTREAM);
    void *unused2;
    HRESULT (METHOD *status)(LPDIRECTSOUNDSTREAM, DWORD *);
    HRESULT (METHOD *submit)(LPDIRECTSOUNDSTREAM, XMEDIAPACKET *, XMEDIAPACKET *);
};

enum { rate = sound_output_rate, first_frames = 2 * rate, packet_frames = rate / 2, packets = 4,
       last_frames = rate, most_pauses = 32 };

/* The three sounds: every sample known and none zero, so each can be
   found in what an output took (test.py's clock_sounds). */
static int16_t first_left(unsigned i) { return (int16_t)(1000 + (i * 7919u) % 20000u); }
static int16_t first_right(unsigned i) { return (int16_t)-(int)(1000 + (i * 104729u) % 16000u); }
static int16_t stream_left(unsigned i) { return (int16_t)-(int)(2000 + (i * 3571u) % 15000u); }
static int16_t stream_right(unsigned i) { return (int16_t)(2000 + (i * 65537u) % 12000u); }
static int16_t last_left(unsigned i) { return (int16_t)(3000 + (i * 48611u) % 9000u); }
static int16_t last_right(unsigned i) { return (int16_t)(3000 + (i * 86243u) % 10000u); }

static int16_t first_sound[2 * first_frames], stream_sound[2 * packets * packet_frames], last_sound[2 * last_frames];

static void fill(int16_t *out, unsigned frames, int16_t (*left)(unsigned), int16_t (*right)(unsigned))
{
    for (unsigned i = 0; i < frames; ++i) {
        out[2 * i] = left(i);
        out[2 * i + 1] = right(i);
    }
}

static unsigned delivered, order[packets];

static void WINAPI completed(LPVOID context, LPVOID packet_context, DWORD status)
{
    (void)context;
    (void)status;
    if (delivered < packets)
        order[delivered] = (unsigned)(uintptr_t)packet_context;
    ++delivered;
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

/* The device's frame, read with no call of the game's (the clock thread
   may be writing it; a torn read could only show a move that happened). */
static uint64_t device_frame(void)
{
    return *(volatile uint64_t *)&sound_device.frame;
}

/* The clock thread's processor time and wakes, from the host's figures
   for the thread the device named. */
static void clock_thread(void)
{
#ifdef __linux__
    DIR *tasks = opendir("/proc/self/task");
    struct dirent *entry;
    while (tasks && (entry = readdir(tasks))) {
        char path[96], text[256] = "";
        snprintf(path, sizeof(path), "/proc/self/task/%s/comm", entry->d_name);
        FILE *file = fopen(path, "r");
        if (!file)
            continue;
        int named = fgets(text, sizeof(text), file) && !strcmp(text, "sound clock\n");
        fclose(file);
        if (!named)
            continue;
        unsigned long long ns = 0, wakes = 0;
        snprintf(path, sizeof(path), "/proc/self/task/%s/schedstat", entry->d_name);
        if ((file = fopen(path, "r"))) {
            if (fscanf(file, "%llu", &ns) != 1)
                ns = 0;
            fclose(file);
        }
        snprintf(path, sizeof(path), "/proc/self/task/%s/status", entry->d_name);
        if ((file = fopen(path, "r"))) {
            while (fgets(text, sizeof(text), file))
                if (sscanf(text, "voluntary_ctxt_switches: %llu", &wakes) == 1)
                    break;
            fclose(file);
        }
        printf("CLOCK_THREAD %llu %llu\n", ns / 1000, wakes);
        closedir(tasks);
        return;
    }
    if (tasks)
        closedir(tasks);
#endif
    printf("CLOCK_THREAD none\n");
}

static LPDIRECTSOUNDBUFFER buffer(int16_t *samples, unsigned frames)
{
    static WAVEFORMATEX format = {WAVE_FORMAT_PCM, 2, rate, 4 * rate, 4, 16, 0};
    DSBUFFERDESC desc = {sizeof(DSBUFFERDESC), 0, 0, &format, NULL, 0};
    LPDIRECTSOUNDBUFFER b = NULL;
    DirectSoundCreateBuffer(&desc, &b);
    if (b)
        IDirectSoundBuffer_SetBufferData(b, samples, frames * 4);
    return b;
}

static int play(const char *list)
{
    unsigned pauses[most_pauses], count = 0;
    for (const char *p = list; *p && count < most_pauses; ++count) {
        pauses[count] = (unsigned)strtoul(p, (char **)&p, 10);
        if (*p == ',')
            ++p;
    }
    if (count < 4) {
        printf("usage: clock_test play PAUSES (at least four)\n");
        return 2;
    }
    fill(first_sound, first_frames, first_left, first_right);
    fill(stream_sound, packets * packet_frames, stream_left, stream_right);
    fill(last_sound, last_frames, last_left, last_right);
    uint64_t start = monotonic_us();
    LPDIRECTSOUND sound = NULL;
    if (DirectSoundCreate(NULL, &sound, NULL) != S_OK || !sound) {
        printf("FAIL no device\n");
        return 1;
    }
    printf("LIVE %d\n", sound_output_live());
    LPDIRECTSOUNDBUFFER first = buffer(first_sound, first_frames), last = buffer(last_sound, last_frames);
    static WAVEFORMATEX format = {WAVE_FORMAT_PCM, 2, rate, 4 * rate, 4, 16, 0};
    DSSTREAMDESC desc = {0, packets, &format, completed, NULL, 0};
    LPDIRECTSOUNDSTREAM stream = NULL;
    if (!first || !last || IDirectSound_CreateSoundStream(sound, &desc, &stream, NULL) != S_OK || !stream) {
        printf("FAIL no buffers or stream\n");
        return 1;
    }
    const struct stream_calls *calls = (const void *)stream->methods;
    static XMEDIAPACKET packet[packets];
    static DWORD done_bytes[packets], status[packets];
    DirectSoundDoWork();
    IDirectSoundBuffer_Play(first, 0, 0, 0);
    unsigned moved = 0, before = 0, after = 0;
    uint64_t longest_work = 0;
    for (unsigned i = 0; i < count; ++i) {
        uint64_t frame = device_frame();
        pause_ms(pauses[i]);
        /* Like a film, collect completions before taking the device lock. */
        if (i >= 2) {
            for (unsigned k = 0; k < packets; ++k) {
                if (__atomic_load_n(&status[k], __ATOMIC_ACQUIRE) == XMEDIAPACKET_STATUS_SUCCESS &&
                    done_bytes[k] != packet_frames * 4)
                    printf("FAIL packet %u completed without its size\n", k + 1);
            }
        }
        moved += device_frame() != frame;
        if (i == 2)
            before = delivered;
        uint64_t called = monotonic_us();
        DirectSoundDoWork();
        if (monotonic_us() - called > longest_work)
            longest_work = monotonic_us() - called;
        if (i == 1) {
            for (unsigned k = 0; k < packets; ++k) {
                packet[k] = (XMEDIAPACKET){stream_sound + 2 * k * packet_frames, packet_frames * 4, &done_bytes[k],
                                           &status[k], (HANDLE)(uintptr_t)(k + 1), NULL};
                if (calls->submit(stream, &packet[k], NULL) != S_OK)
                    printf("FAIL packet %u refused\n", k + 1);
            }
        } else if (i == 2) {
            after = delivered;
            IDirectSoundBuffer_Play(last, 0, 0, 0);
        }
    }
    printf("WORK_US %llu\n", (unsigned long long)longest_work);
    clock_thread();
    printf("MOVED %u %u\n", moved, count);
    printf("CALLBACKS %u %u", before, after);
    for (unsigned k = 0; k < packets && k < delivered; ++k)
        printf(" %u", order[k]);
    printf("\n");
    calls->release(stream);
    IDirectSoundBuffer_Release(first);
    IDirectSoundBuffer_Release(last);
    IDirectSound_Release(sound);
#ifdef __linux__
    struct rusage usage;
    getrusage(RUSAGE_SELF, &usage);
    printf("CPU_US %llu\n", (unsigned long long)usage.ru_utime.tv_sec * 1000000u + usage.ru_utime.tv_usec +
                            (unsigned long long)usage.ru_stime.tv_sec * 1000000u + usage.ru_stime.tv_usec);
#else
    printf("CPU_US none\n");
#endif
    printf("WALL_US %llu\n", (unsigned long long)(monotonic_us() - start));
    return 0;
}

#ifdef __linux__
enum { room_loud_s = 2, room_quiet_s = 30, room_last_s = 10 };

/* The test clock moved on under the device's lock, so the clock thread
   never reads it half written. */
static void advance(DWORD ms)
{
    sound_lock();
    test_advance(ms);
    sound_unlock();
}

static int jump(void)
{
    enum { hours_ms = 8 * 3600 * 1000, voices = 24 };
    test_clock(1000);
    LPDIRECTSOUND sound = NULL;
    if (DirectSoundCreate(NULL, &sound, NULL) != S_OK || !sound) {
        printf("FAIL no device\n");
        return 1;
    }
    fill(first_sound, first_frames, first_left, first_right);
    fill(last_sound, last_frames, last_left, last_right);
    LPDIRECTSOUNDBUFFER b[voices];
    for (unsigned i = 0; i < voices; ++i) {
        b[i] = i ? buffer(last_sound, last_frames) : buffer(first_sound, first_frames);
        if (!b[i])
            return 1;
        IDirectSoundBuffer_Play(b[i], 0, 0, i != 0);
    }
    advance(10);
    DirectSoundDoWork();
    uint64_t before = sound_device.frame, called = monotonic_us();
    advance(hours_ms);
    DirectSoundDoWork();
    uint64_t after = sound_device.frame, took = monotonic_us() - called;
    advance(10);
    DirectSoundDoWork();
    DWORD once = 0, round = 0;
    IDirectSoundBuffer_GetStatus(b[0], &once);
    IDirectSoundBuffer_GetStatus(b[1], &round);
    printf("JUMP %llu %llu %lu %lu %llu\n", (unsigned long long)(after - before),
           (unsigned long long)(sound_device.frame - after), (unsigned long)once & 1, (unsigned long)round & 1,
           (unsigned long long)took);
    for (unsigned i = 0; i < voices; ++i)
        IDirectSoundBuffer_Release(b[i]);
    IDirectSound_Release(sound);
    return 0;
}

static uint64_t thread_ns(void)
{
    struct timespec now;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &now);
    return (uint64_t)now.tv_sec * 1000000000u + (unsigned long)now.tv_nsec;
}

static int rooms(void)
{
    struct sound_image *image = calloc(1, sizeof(*image));
    if (!image)
        return 1;
    sound_device.image = image;
    for (DWORD effect = 8; effect <= 9; ++effect) {
        DSFX_HIGH_LEVEL_EFFECT_DESCRIPTION *d = &image->settings[effect];
        port_dsi3dl2reverb *r = &d->I3DL2Reverb;
        d->effectType = DSFX_EFFECT_TYPE_I3DL2REVERB;
        r->lRoom = -1000;
        r->lRoomHF = -300;
        r->flDecayTime = effect == 9 ? 1.0f : 0.8f;
        r->flDecayHFRatio = 0.83f;
        r->lReflections = -2602;
        r->flReflectionsDelay = 0.007f;
        r->lReverb = 200;
        r->flReverbDelay = 0.011f;
        r->flDiffusion = 100;
        r->flDensity = 100;
        r->flHFReference = 5000;
        sound_room_set(image, effect);
    }
    static struct sound_mix mix;
    const unsigned block = sound_block_frames, loud = room_loud_s * rate / block,
                   blocks = (room_loud_s + room_quiet_s) * rate / block, last = blocks - room_last_s * rate / block;
    uint64_t loud_ns = 0, last_ns = 0;
    unsigned long sounding = 0, silent_end = 0;
    uint32_t noise = 12345;
    for (unsigned k = 0; k < blocks; ++k) {
        for (unsigned i = 0; i < block; ++i) {
            double v = 0;
            if (k < loud) {
                noise = noise * 1103515245u + 12345u;
                v = (double)((noise >> 16) % 6001) - 3000;
            }
            mix.send[0][i] = (struct sound_pair){v, -v / 2};
            mix.send[1][i] = (struct sound_pair){v / 4, v * 3 / 4};
            mix.dry[i] = (struct sound_pair){0, 0};
        }
        uint64_t before = thread_ns();
        sound_room_mix(&mix, block);
        uint64_t spent = thread_ns() - before;
        if (k < loud)
            loud_ns += spent;
        else if (k >= last)
            last_ns += spent;
        for (unsigned i = 0; i < block; ++i) {
            int zero = mix.dry[i].left == 0 && mix.dry[i].right == 0;
            silent_end = zero ? silent_end + 1 : 0;
            if (k >= last && !zero)
                ++sounding;
        }
    }
    sound_device.image = NULL;
    sound_room_reset(image);
    free(image);
    printf("ROOMS %llu %llu %lu %lu\n", (unsigned long long)(loud_ns / (loud * block)),
           (unsigned long long)(last_ns / ((blocks - last) * block)), sounding, silent_end);
    return 0;
}
#endif

int main(int argc, char **argv)
{
    if (argc > 2 && !strcmp(argv[1], "play")) {
        int code = play(argv[2]);
        if (code)
            return code;
#ifdef __linux__
    } else if (argc == 2 && !strcmp(argv[1], "rooms")) {
        int code = rooms();
        if (code)
            return code;
    } else if (argc == 2 && !strcmp(argv[1], "jump")) {
        int code = jump();
        if (code)
            return code;
#endif
    } else {
        printf("usage: clock_test play PAUSES | rooms | jump\n");
        return 2;
    }
    printf("DONE\n");
    return 0;
}
