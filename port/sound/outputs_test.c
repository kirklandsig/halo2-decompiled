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
   A numbered frame i holds i's low 15 bits on the left, the rest on the right.
   Before the mode, "silent" writes zeros in place of every sample (the runs
   through a real host library, so nothing can be heard even if it plays),
   "wait MS" waits that long after the close before the program ends (so a
   thread a library left behind runs while the program still does), and
   "limit SECONDS" ends the program with status 5 after that long, from a
   thread that is running before anything else starts. (The Windows
   start-up's own time limit starts its thread just before main, and under
   Wine a program that ends while that thread is still starting is now
   and then ended with a fault of Wine's own: 98 runs in 1,200 of a program
   that ends at once, on a busy host. This one is never starting at the
   end.) */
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

static uint64_t now_us(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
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
        unsigned frames = count < block ? (unsigned)count : block;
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
    unsigned long blocks = (count + block - 1) / block, done = 0;
    unsigned long share_us = blocks ? spread_us / blocks : 0;
    while (count) {
        unsigned frames = count < block ? (unsigned)count : block;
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

int main(int argc, char **argv)
{
    unsigned long wait_ms = 0;
    for (;;) {
        if (argc > 1 && !strcmp(argv[1], "silent")) {
            silent = 1;
            --argc;
            ++argv;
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
        printf("usage: outputs_test [silent] [wait MS] [limit SECONDS] replay FILE [paced] | burst FRAMES | gap | "
               "passes FRAMES MS,... | six FRAMES\n");
        return 2;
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
