/* The driver of test.py's host outputs part: it opens the output the
   environment selects as the mixer does, writes a stream through it in the
   mixer's blocks of at most 256 frames, closes it, and prints what it saw.
   Built for Linux and as a Windows program. Its modes:
     replay FILE [paced]  the frames of a stereo wave file (the mixer's own
                          output), all at once or at the rate they play
     burst FRAMES         numbered frames, all at once
     gap                  100 ms of numbered frames, 300 ms of nothing, 100 ms more
     passes FRAMES MS,... [SPREAD]
                          numbered frames as the game's mixer brings them when
                          its frames come slowly: once a pass, every frame due
                          since the last pass on the real clock, at once (or
                          spread over SPREAD ms, as the mixer takes a while to
                          render a long pause); the pass lengths (ms) go round
     six FRAMES           frames of six channels (HALO2_PORT_SOUND_CHANNELS=6),
                          all at once: frame i holds i % 7000, -(i % 5000),
                          3 * i % 4000, 12345, 5 * i % 3000 - 1500 and, every
                          hundredth frame, 32000 and on the front left 20000
     steps STEP...        a host that fails, step by step: "open" and "close"
                          the output, "write:MS" numbered frames every 10 ms
                          for that long (the numbers go on from step to step
                          and from device to device), "behind" for the delay in
                          frames, "sleep:MS", and on Linux
                          "set:NAME=VALUE" a setting of the stand-in, read by
                          the calls it gets after that, and "wall:SECONDS" the
                          wall clock that much ahead (so a wait until a time
                          read from it lasts as it does when the user sets the
                          clock back that much in the middle), and "nap:MS"
                          the steady clock an hour ahead MS from now, as when
                          the machine sleeps in the middle of what comes
                          next (Windows's counts the sleep). Each open and
                          close is printed with how long it took (ms), each
                          open and sleep with the channels the device has
   A numbered frame i holds i's low 15 bits on the left, the rest on the right.
   Before the mode, "pieces N" writes numbered frames N at a time, as the
   mixer does while a sound's pitch or level swings (modulation.c), "silent"
   writes zeros in place of every sample (the runs through a real host
   library, so nothing can be heard even if it plays), "wait MS" waits that
   long after the close before the program ends (so a thread a library left
   behind runs while the program still does), and "limit SECONDS" ends the
   program with status 5 after that long, from a thread that is running
   before anything else starts: under Wine a program that ends while a thread
   of its own is still starting can fault. */
#define _POSIX_C_SOURCE 200809L
#include "host_output.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { block = 256, long_write_us = 20000 };

/* The writes, the longest in microseconds, and those over 20 ms. */
static unsigned long writes, longest_us, long_writes;
static int stopped, silent;
static unsigned piece = block; /* the numbered frames of one write, at most */

#ifdef __linux__
/* The program is linked so that its own reads of a clock come to the wrapper
   below; the test's own times are the real clock's. */
int __real___clock_gettime64(clockid_t which, struct timespec *now);
#define real_gettime __real___clock_gettime64
#else
#define real_gettime clock_gettime
#endif

#ifdef _WIN32
/* The Windows program is linked so that every sleep comes here. With
   SOUND_TEST_TICK_US set, a sleep lasts to the end of a whole tick that
   long, as on a PC whose timer nobody has made finer (15,625 us there; the
   game's own start-up asks for 1 ms). */
int __real_port_host_nanosleep(const struct timespec *wait, struct timespec *left);
int __wrap_port_host_nanosleep(const struct timespec *wait, struct timespec *left);
int __wrap_port_host_nanosleep(const struct timespec *wait, struct timespec *left)
{
    const char *tick = getenv("SOUND_TEST_TICK_US");
    unsigned long us = tick ? strtoul(tick, NULL, 10) : 0;
    if (!us)
        return __real_port_host_nanosleep(wait, left);
    uint64_t ticks = ((uint64_t)wait->tv_sec * 1000000u + (unsigned long)(wait->tv_nsec / 1000) + us - 1) / us;
    struct timespec whole = {(time_t)(ticks * us / 1000000), (long)(ticks * us % 1000000) * 1000};
    return __real_port_host_nanosleep(&whole, left);
}
#endif

static uint64_t now_us(void)
{
    struct timespec now;
    real_gettime(CLOCK_MONOTONIC, &now);
    return (uint64_t)now.tv_sec * 1000000u + (unsigned long)(now.tv_nsec / 1000);
}

static void sleep_us(unsigned long us)
{
    struct timespec pause = {(time_t)(us / 1000000), (long)(us % 1000000) * 1000};
    nanosleep(&pause, NULL);
}

/* The time limit's thread: running (said under the lock), then asleep. */
static pthread_mutex_t limit_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t limit_running = PTHREAD_COND_INITIALIZER;
static int limit_started;

static void *limit(void *seconds)
{
    pthread_mutex_lock(&limit_lock);
    limit_started = 1;
    pthread_cond_signal(&limit_running);
    pthread_mutex_unlock(&limit_lock);
    for (unsigned long left = (unsigned long)(uintptr_t)seconds; left; --left)
        sleep_us(1000000);
    printf("TIME LIMIT\n"); /* exit writes it out */
    exit(5);
    return NULL;
}

/* 0 once the thread runs. */
static int start_limit(unsigned long seconds)
{
    pthread_t thread;
    if (pthread_create(&thread, NULL, limit, (void *)(uintptr_t)seconds))
        return -1;
    pthread_detach(thread);
    pthread_mutex_lock(&limit_lock);
    while (!limit_started)
        pthread_cond_wait(&limit_running, &limit_lock);
    pthread_mutex_unlock(&limit_lock);
    return 0;
}

#ifdef __linux__
/* The wall clock's lead in seconds ("wall"), and the times from which the
   steady clock is an hour further ahead each ("nap"; only added to, so the
   outputs' thread, which reads the clock meanwhile, never sees it go back). */
static long wall_ahead;
enum { most_naps = 8, nap_s = 3600 };
static uint64_t nap_at[most_naps];
static unsigned naps;
int __wrap___clock_gettime64(clockid_t which, struct timespec *now)
{
    int answer = __real___clock_gettime64(which, now);
    if (!answer && which == CLOCK_REALTIME)
        now->tv_sec += wall_ahead;
    if (!answer && which == CLOCK_MONOTONIC) {
        uint64_t real = (uint64_t)now->tv_sec * 1000000u + (unsigned long)(now->tv_nsec / 1000);
        for (unsigned i = __atomic_load_n(&naps, __ATOMIC_ACQUIRE); i--;)
            now->tv_sec += real >= nap_at[i] ? nap_s : 0;
    }
    return answer;
}
#endif

/* One write as the mixer makes it, timed. */
static void put(const int16_t *stereo, unsigned frames)
{
    static const int16_t zeros[2 * block];
    if (stopped || !sound_output_active())
        return;
    if (silent)
        stereo = zeros;
    uint64_t start = now_us();
    sound_output_write(stereo, frames);
    unsigned long took = (unsigned long)(now_us() - start);
    if (took > longest_us)
        longest_us = took;
    if (took > long_write_us)
        ++long_writes;
    ++writes;
    if (!sound_output_active())
        stopped = 1;
}

/* Frames first to first + count, numbered, in blocks. */
static void numbered(unsigned long first, unsigned long count)
{
    int16_t stereo[2 * block];
    while (count) {
        unsigned frames = count < piece ? (unsigned)count : piece;
        for (unsigned i = 0; i < frames; ++i) {
            stereo[2 * i] = (int16_t)((first + i) & 0x7fff);
            stereo[2 * i + 1] = (int16_t)((first + i) >> 15);
        }
        put(stereo, frames);
        first += frames;
        count -= frames;
    }
}

/* Frames of six channels (the form above), in blocks. */
static void six(unsigned long count)
{
    static int16_t samples[6 * block];
    for (unsigned long at = 0; at < count;) {
        unsigned frames = count - at < block ? (unsigned)(count - at) : block;
        for (unsigned i = 0; i < frames; ++i, ++at) {
            int16_t *frame = samples + 6 * i;
            frame[0] = (int16_t)(at % 100 ? at % 7000 : 20000);
            frame[1] = (int16_t)-(long)(at % 5000);
            frame[2] = (int16_t)(3 * at % 4000);
            frame[3] = 12345;
            frame[4] = (int16_t)(at % 100 ? (long)(5 * at % 3000) - 1500 : 32000);
            frame[5] = frame[4];
        }
        put(samples, frames);
    }
}

/* The data of a 44-byte-header stereo wave file, as test.py's captures are. */
static int replay(const char *path, int paced)
{
    FILE *file = fopen(path, "rb");
    unsigned char header[44];
    int16_t stereo[2 * block];
    if (!file || fread(header, 1, sizeof(header), file) != sizeof(header)) {
        printf("NO FILE\n");
        if (file)
            fclose(file);
        return 0;
    }
    unsigned long sent = 0;
    uint64_t start = now_us();
    size_t frames;
    while ((frames = fread(stereo, 4, block, file)) > 0) {
        if (paced) {
            uint64_t due = start + (uint64_t)(sent / 48) * 1000;
            uint64_t now = now_us();
            if (due > now)
                sleep_us((unsigned long)(due - now));
        }
        put(stereo, (unsigned)frames);
        sent += frames;
    }
    fclose(file);
    printf("SENT %lu\n", sent);
    return 1;
}

/* Numbered frames spread over a time: each block when its share of the
   time has passed (a block late goes at once, so a host whose short
   sleeps last longer, as Wine's do, still ends on time). */
static void spread_numbered(unsigned long first, unsigned long count, unsigned long spread_us)
{
    uint64_t start = now_us();
    unsigned long blocks = (count + piece - 1) / piece, done = 0;
    unsigned long share_us = blocks ? spread_us / blocks : 0;
    while (count) {
        unsigned frames = count < piece ? (unsigned)count : piece;
        numbered(first, frames);
        first += frames;
        count -= frames;
        ++done;
        if (count && share_us) {
            uint64_t due = start + (uint64_t)share_us * done, now = now_us();
            if (due > now)
                sleep_us((unsigned long)(due - now));
        }
    }
}

/* The game updates its sound once a frame, after drawing it, and that
   update renders the whole time since the last one (port/sound/README.md);
   this does the same with numbered frames. */
static void passes(unsigned long total, const char *lengths, unsigned long spread_ms)
{
    uint64_t start = now_us(), due = start;
    unsigned long sent = 0, count = 0, late_us = 0;
    const char *next = lengths;
    while (sent < total) {
        char *end;
        unsigned long ms = strtoul(next, &end, 10);
        next = *end == ',' ? end + 1 : lengths;
        due += (uint64_t)(ms ? ms : 1) * 1000;
        uint64_t now = now_us();
        if (due > now)
            sleep_us((unsigned long)(due - now));
        now = now_us();
        if (now > due && now - due > late_us)
            late_us = (unsigned long)(now - due);
        unsigned long elapsed = (unsigned long)(now - start);
        unsigned long frames = elapsed / 1000 * (48000 / 1000) + elapsed % 1000 * (48000 / 1000) / 1000;
        if (frames > total)
            frames = total;
        spread_numbered(sent, frames - sent, spread_ms * 1000);
        sent = frames;
        ++count;
    }
    printf("PASSES %lu %lu\n", count, late_us);
    printf("SENT %lu\n", sent);
}

#ifdef __linux__
/* "set:NAME=VALUE" (or with nothing for the value). Every name is in the
   environment before the first device, so a later change is
   made in its place, while the outputs' thread may be reading another. */
static void set_name(const char *step, int only_name)
{
    char name[64];
    const char *value = strchr(step, '=');
    size_t length = value ? (size_t)(value - step) : 0;
    if (!length || length >= sizeof(name))
        return;
    memcpy(name, step, length);
    name[length] = 0;
    if (only_name)
        setenv(name, "", 0);
    else
        setenv(name, value + 1, 1);
}
#endif

static int steps(int count, char **step)
{
    unsigned long sent = 0, device = 0;
    unsigned channels = 0;
#ifdef __linux__
    for (int i = 0; i < count; ++i)
        if (!strncmp(step[i], "set:", 4))
            set_name(step[i] + 4, 1);
#endif
    for (int i = 0; i < count; ++i) {
        const char *value = strchr(step[i], ':');
        unsigned long number = value ? strtoul(value + 1, NULL, 10) : 0;
        uint64_t start = now_us();
        if (!strcmp(step[i], "open")) {
            stopped = 0;
            sound_output_open();
            channels = sound_output_channels();
            printf("OPEN %lu %d %lu %u\n", ++device, sound_output_active(), (unsigned long)(now_us() - start) / 1000,
                   channels);
        } else if (!strcmp(step[i], "close")) {
            sound_output_close();
            channels = 0;
            printf("CLOSE %lu %lu\n", device, (unsigned long)(now_us() - start) / 1000);
        } else if (!strncmp(step[i], "write:", 6)) {
            unsigned long first = sent;
            for (unsigned long ms = 0; ms < number; ms += 10) {
                uint64_t due = start + (uint64_t)ms * 1000, now = now_us();
                if (due > now)
                    sleep_us((unsigned long)(due - now));
                numbered(sent, 480);
                sent += 480;
            }
            printf("WROTE %lu %lu %lu %d\n", device, first, sent, sound_output_active());
        } else if (!strcmp(step[i], "behind")) {
            printf("BEHIND %u\n", sound_output_behind());
        } else if (!strncmp(step[i], "sleep:", 6)) {
            sleep_us(number * 1000);
            printf("SLEPT %lu %u\n", device, sound_output_channels());
            if (channels && channels != sound_output_channels())
                return 0; /* a late answer must never change an open device */
#ifdef __linux__
        } else if (!strncmp(step[i], "set:", 4)) {
            set_name(step[i] + 4, 0);
        } else if (!strncmp(step[i], "wall:", 5)) {
            wall_ahead = (long)number;
        } else if (!strncmp(step[i], "nap:", 4) && naps < most_naps) {
            nap_at[naps] = start + (uint64_t)number * 1000;
            __atomic_store_n(&naps, naps + 1, __ATOMIC_RELEASE);
#endif
        } else {
            printf("UNKNOWN STEP %s\n", step[i]);
            return 0;
        }
        fflush(stdout);
    }
    return 1;
}

int main(int argc, char **argv)
{
    unsigned long wait_ms = 0;
    for (;;) {
        if (argc > 1 && !strcmp(argv[1], "silent")) {
            silent = 1;
            --argc;
            ++argv;
        } else if (argc > 2 && !strcmp(argv[1], "pieces")) {
            piece = (unsigned)strtoul(argv[2], NULL, 10);
            piece = piece && piece < block ? piece : block;
            argc -= 2;
            argv += 2;
        } else if (argc > 2 && !strcmp(argv[1], "wait")) {
            wait_ms = strtoul(argv[2], NULL, 10);
            argc -= 2;
            argv += 2;
        } else if (argc > 2 && !strcmp(argv[1], "limit")) {
            if (start_limit(strtoul(argv[2], NULL, 10))) {
                printf("NO LIMIT\n");
                return 2;
            }
            argc -= 2;
            argv += 2;
        } else {
            break;
        }
    }
    if (argc < 2) {
        printf("usage: outputs_test [silent] [pieces N] [wait MS] [limit SECONDS] replay FILE [paced] | burst FRAMES | gap | "
               "passes FRAMES MS,... | six FRAMES | steps STEP...\n");
        return 2;
    }
    if (!strcmp(argv[1], "steps")) {
        int ok = steps(argc - 2, argv + 2);
        printf("WRITES %lu %lu %lu\nDONE\n", writes, longest_us, long_writes);
        return ok ? 0 : 2;
    }
    sound_output_open();
    printf("ACTIVE %d\n", sound_output_active());
    int ok = 1;
    if (!strcmp(argv[1], "replay") && argc > 2)
        ok = replay(argv[2], argc > 3 && !strcmp(argv[3], "paced"));
    else if (!strcmp(argv[1], "burst") && argc > 2)
        numbered(0, strtoul(argv[2], NULL, 10));
    else if (!strcmp(argv[1], "passes") && argc > 3)
        passes(strtoul(argv[2], NULL, 10), argv[3], argc > 4 ? strtoul(argv[4], NULL, 10) : 0);
    else if (!strcmp(argv[1], "six") && argc > 2 && sound_output_channels() == 6)
        six(strtoul(argv[2], NULL, 10));
    else if (!strcmp(argv[1], "gap")) {
        numbered(0, 4800);
        sleep_us(300000);
        numbered(4800, 4800);
    } else
        ok = 0;
    printf("WRITES %lu %lu %lu\n", writes, longest_us, long_writes);
    if (stopped)
        printf("STOPPED\n");
    sound_output_close();
    if (wait_ms)
        sleep_us(wait_ms * 1000);
    printf("DONE\n");
    return ok ? 0 : 2;
}
