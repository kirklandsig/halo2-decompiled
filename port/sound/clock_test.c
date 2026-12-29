/* Tests the device clock between game calls and after a long pause.
   It also measures how much CPU time the mixer takes as a room's echo fades.
   Start at main at the end of the file. It selects play, jump or rooms.
   test_clock.py checks the samples and the figures printed here.

   play PAUSES (Linux and Windows) simulates slow game frames on the real
   clock. Give four to 32 comma-separated pauses in milliseconds.
   LIVE reports a host output. MOVED counts pauses during which the device
   renders on its own. CALLBACKS gives the completion counts before and
   after the third work call following a pause, then the packet order.
   WORK_US is the longest work call after any pause. CPU_US and WALL_US give process CPU
   time and elapsed time. Linux also reports the clock thread's CPU time
   and voluntary context switches. CPU figures are unavailable on Windows.

   jump (Linux) advances the test clock eight hours with one 2 s sound
   playing once and 23 buffers looping. JUMP gives the frames rendered
   across the jump and over the next 10 ms, the playing flags for the
   first two buffers and the time spent on the jump in microseconds.

   rooms HIGHS RATIO (Linux) sets the high-frequency level and decay
   ratio of two rooms. It feeds them 2 s of noise and 30 s of silence.
   ROOMS gives CPU nanoseconds per frame during the noise and the final
   10 s, nonzero frames in those 10 s and consecutive silent frames at
   the end. A fading echo can get stuck at a subnormal value and stay
   expensive to mix indefinitely. */
#include "checks.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __linux__
#include <dirent.h>
#include <sys/resource.h>
#endif

ENTRY(DirectSoundCreate, 12);
ENTRY(DirectSoundDoWork, 0);
ENTRY(IDirectSound_CreateSoundStream, 16);
ENTRY(IDirectSoundBuffer_SetBufferData, 12);
ENTRY(IDirectSoundBuffer_Play, 16);
ENTRY(IDirectSoundBuffer_GetStatus, 8);
ENTRY(IDirectSoundBuffer_Release, 4);
ENTRY(IDirectSound_Release, 4);

enum { rate = sound_output_rate, first_frames = 2 * rate, packet_frames = rate / 2, packets = 4,
       last_frames = rate, most_pauses = 32 };

/* The three sounds: every sample known and none zero, so each can be
   found in what an output took (test_clock.py's clock_sounds). */
static int16_t first_left(unsigned i) { return (int16_t)(1000 + (i * 7919u) % 20000u); }
static int16_t first_right(unsigned i) { return (int16_t)-(int)(1000 + (i * 104729u) % 16000u); }
static int16_t stream_left(unsigned i) { return (int16_t)-(int)(2000 + (i * 3571u) % 15000u); }
static int16_t stream_right(unsigned i) { return (int16_t)(2000 + (i * 65537u) % 12000u); }
static int16_t last_left(unsigned i) { return (int16_t)(3000 + (i * 48611u) % 9000u); }
static int16_t last_right(unsigned i) { return (int16_t)(3000 + (i * 86243u) % 10000u); }

static int16_t first_sound[2 * first_frames], stream_sound[2 * packets * packet_frames], last_sound[2 * last_frames];

static unsigned delivered, order[packets];

static void WINAPI completed(LPVOID context, LPVOID packet_context, DWORD status)
{
    (void)context;
    (void)status;
    if (delivered < packets)
        order[delivered] = (unsigned)(uintptr_t)packet_context;
    ++delivered;
}

/* The device's frame, read with no call of the game's (the clock thread
   may be writing it; a torn read could only show a move that happened). */
static uint64_t device_frame(void)
{
    return *(volatile uint64_t *)&sound_device.frame;
}

/* Prints the device clock thread's CPU time in microseconds and its
   voluntary context switches, or "none" if the thread is unavailable. */
static void print_clock_thread(void)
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
        unsigned long long ns = 0, voluntary_switches = 0;
        snprintf(path, sizeof(path), "/proc/self/task/%s/schedstat", entry->d_name);
        if ((file = fopen(path, "r"))) {
            if (fscanf(file, "%llu", &ns) != 1)
                ns = 0;
            fclose(file);
        }
        snprintf(path, sizeof(path), "/proc/self/task/%s/status", entry->d_name);
        if ((file = fopen(path, "r"))) {
            while (fgets(text, sizeof(text), file))
                if (sscanf(text, "voluntary_ctxt_switches: %llu", &voluntary_switches) == 1)
                    break;
            fclose(file);
        }
        printf("CLOCK_THREAD %llu %llu\n", ns / 1000, voluntary_switches);
        closedir(tasks);
        return;
    }
    if (tasks)
        closedir(tasks);
#endif
    printf("CLOCK_THREAD none\n");
}

static WAVEFORMATEX stereo = {WAVE_FORMAT_PCM, 2, rate, 4 * rate, 4, 16, 0};

static LPDIRECTSOUNDBUFFER buffer(int16_t *samples, unsigned frames)
{
    DSBUFFERDESC desc = {sizeof(DSBUFFERDESC), 0, 0, &stereo, NULL, 0};
    LPDIRECTSOUNDBUFFER b = NULL;
    DirectSoundCreateBuffer(&desc, &b);
    if (b)
        IDirectSoundBuffer_SetBufferData(b, samples, frames * 4);
    return b;
}

/* A 2 s buffer, a stream of four half-second packets and a 1 s buffer. */
struct sounds {
    LPDIRECTSOUND device;
    LPDIRECTSOUNDBUFFER first, last;
    LPDIRECTSOUNDSTREAM stream;
    const struct stream_calls *calls;
};
static DWORD done_bytes[packets], status[packets];

static const char *make_sounds(struct sounds *s)
{
    DSSTREAMDESC desc = {0, packets, &stereo, completed, NULL, 0};
    test_fill_pairs(first_sound, first_frames, first_left, first_right);
    test_fill_pairs(stream_sound, packets * packet_frames, stream_left, stream_right);
    test_fill_pairs(last_sound, last_frames, last_left, last_right);
    if (DirectSoundCreate(NULL, &s->device, NULL) != S_OK || !s->device)
        return "no device";
    s->first = buffer(first_sound, first_frames);
    s->last = buffer(last_sound, last_frames);
    if (!s->first || !s->last ||
        IDirectSound_CreateSoundStream(s->device, &desc, &s->stream, NULL) != S_OK || !s->stream)
        return "no buffers or stream";
    s->calls = test_stream_calls(s->stream);
    return NULL;
}

static void submit_packets(const struct sounds *s)
{
    static XMEDIAPACKET packet[packets];
    for (unsigned k = 0; k < packets; ++k) {
        packet[k] = (XMEDIAPACKET){stream_sound + 2 * k * packet_frames, packet_frames * 4, &done_bytes[k], &status[k],
                                   (HANDLE)(uintptr_t)(k + 1), NULL};
        if (s->calls->submit(s->stream, &packet[k], NULL) != S_OK)
            printf("FAIL packet %u refused\n", k + 1);
    }
}

/* Checks that each successful packet already has its completed byte count.
   A film checks completion without taking the device lock. */
static void check_packets(void)
{
    for (unsigned k = 0; k < packets; ++k)
        if (__atomic_load_n(&status[k], __ATOMIC_ACQUIRE) == XMEDIAPACKET_STATUS_SUCCESS &&
            done_bytes[k] != packet_frames * 4)
            printf("FAIL packet %u completed without its size\n", k + 1);
}

/* The program's processor time, and the elapsed time since START. */
static void print_times(uint64_t start)
{
#ifdef __linux__
    struct rusage usage;
    getrusage(RUSAGE_SELF, &usage);
    printf("CPU_US %llu\n", (unsigned long long)usage.ru_utime.tv_sec * 1000000u + usage.ru_utime.tv_usec +
                            (unsigned long long)usage.ru_stime.tv_sec * 1000000u + usage.ru_stime.tv_usec);
#else
    printf("CPU_US none\n");
#endif
    printf("WALL_US %llu\n", (unsigned long long)(port_monotonic_us() - start));
}

/* Plays two buffers and a stream across simulated slow game frames.
   The first buffer starts before the first pause, the stream's packets go
   in after the second and the last buffer starts after the third.
   Calls DirectSoundDoWork after each pause and reports how many pauses
   the device advances through on its own and when the packet completions arrive. */
static void play_sounds(const struct sounds *s, const unsigned *pauses, unsigned count)
{
    unsigned moved = 0, before = 0, after = 0;
    uint64_t longest_work = 0;
    DirectSoundDoWork();
    IDirectSoundBuffer_Play(s->first, 0, 0, 0);
    for (unsigned i = 0; i < count; ++i) {
        uint64_t frame = device_frame();
        test_pause_ms(pauses[i]);
        if (i >= 2)
            check_packets();
        moved += device_frame() != frame;
        if (i == 2)
            before = delivered;
        uint64_t called = port_monotonic_us();
        DirectSoundDoWork();
        uint64_t took = port_monotonic_us() - called;
        longest_work = took > longest_work ? took : longest_work;
        if (i == 1) {
            submit_packets(s);
        } else if (i == 2) {
            after = delivered;
            IDirectSoundBuffer_Play(s->last, 0, 0, 0);
        }
    }
    printf("WORK_US %llu\n", (unsigned long long)longest_work);
    print_clock_thread();
    printf("MOVED %u %u\n", moved, count);
    printf("CALLBACKS %u %u", before, after);
    for (unsigned k = 0; k < packets && k < delivered; ++k)
        printf(" %u", order[k]);
    printf("\n");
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
    uint64_t start = port_monotonic_us();
    struct sounds s = {0};
    const char *missing = make_sounds(&s);
    if (missing) {
        printf("FAIL %s\n", missing);
        return 1;
    }
    printf("LIVE %d\n", sound_output_live());
    play_sounds(&s, pauses, count);
    s.calls->release(s.stream);
    IDirectSoundBuffer_Release(s.first);
    IDirectSoundBuffer_Release(s.last);
    IDirectSound_Release(s.device);
    print_times(start);
    return 0;
}

#ifdef __linux__
enum { room_loud_s = 2, room_quiet_s = 30, room_last_s = 10 };

/* The test clock moved on under the device's lock, so the clock thread
   never reads it half written. */
static void advance(DWORD ms)
{
    sound_lock_and_mix();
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
    test_fill_pairs(first_sound, first_frames, first_left, first_right);
    test_fill_pairs(last_sound, last_frames, last_left, last_right);
    LPDIRECTSOUNDBUFFER b[voices];
    for (unsigned i = 0; i < voices; ++i) {
        b[i] = i ? buffer(last_sound, last_frames) : buffer(first_sound, first_frames);
        if (!b[i])
            return 1;
        IDirectSoundBuffer_Play(b[i], 0, 0, i ? play_looping : 0);
    }
    advance(10);
    DirectSoundDoWork();
    uint64_t before = sound_device.frame, called = port_monotonic_us();
    advance(hours_ms);
    DirectSoundDoWork();
    uint64_t after = sound_device.frame, took = port_monotonic_us() - called;
    advance(10);
    DirectSoundDoWork();
    DWORD once = 0, round = 0;
    IDirectSoundBuffer_GetStatus(b[0], &once);
    IDirectSoundBuffer_GetStatus(b[1], &round);
    printf("JUMP %llu %llu %lu %lu %llu\n", (unsigned long long)(after - before),
           (unsigned long long)(sound_device.frame - after), (unsigned long)once & DSBSTATUS_PLAYING,
           (unsigned long)round & DSBSTATUS_PLAYING,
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

static int rooms(LONG room_highs, float decay_highs)
{
    struct sound_image *image = calloc(1, sizeof(*image));
    if (!image)
        return 1;
    sound_device.image = image;
    /* Both test rooms have faint reflections after 7 ms and a stronger echo 11 ms later.
       Full diffusion and density exercise the filters and delay lines in both rooms.
       Only the decay times differ, so their echoes die away at different rates. */
    for (DWORD effect = second_room_effect; effect <= first_room_effect; ++effect) {
        DSFX_HIGH_LEVEL_EFFECT_DESCRIPTION *d = &image->settings[effect];
        port_dsi3dl2reverb *r = &d->I3DL2Reverb;
        d->effectType = DSFX_EFFECT_TYPE_I3DL2REVERB;
        r->lRoom = -1000;
        r->lRoomHF = room_highs;
        r->flDecayTime = effect == first_room_effect ? 1.0f : 0.8f;
        r->flDecayHFRatio = decay_highs;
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

/* Runs the part that the arguments name and returns its exit status. Returns -1 where this system has no such part or the
   part's own arguments are not all there. */
static int run_part(int argc, char **argv)
{
    if (argc > 2 && !strcmp(argv[1], "play"))
        return play(argv[2]);
#ifdef __linux__
    if (argc == 4 && !strcmp(argv[1], "rooms"))
        return rooms(strtol(argv[2], NULL, 10), (float)atof(argv[3]));
    if (argc == 2 && !strcmp(argv[1], "jump"))
        return jump();
#endif
    return -1;
}

int main(int argc, char **argv)
{
    int code = run_part(argc, argv);
    if (code < 0) {
        printf("usage: clock_test play PAUSES | rooms HIGHS RATIO | jump\n");
        return 2;
    }
    if (code)
        return code;
    printf("DONE\n");
    return 0;
}
