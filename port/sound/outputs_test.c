/* The driver of test.py's host outputs part: it opens the output the
   environment selects as the mixer does, writes a stream through it in the
   mixer's blocks of at most 256 frames, closes it, and prints what it saw.
   Built for Linux and as a Windows program. Its modes:
     replay FILE [paced]  the frames of a stereo wave file (the mixer's own
                          output), all at once or at the rate they play
     burst FRAMES         numbered frames, all at once
     gap                  100 ms of numbered frames, 300 ms of nothing, 100 ms more
     passes FRAMES MS,...  numbered frames as the game's mixer brings them when
                          its frames come slowly: once a pass, every frame due
                          since the last pass on the real clock, at once; the
                          pass lengths (ms) go round
   A numbered frame i holds i's low 15 bits on the left, the rest on the right.
   A first argument "silent" writes zeros in place of every sample (the runs
   through a real host library, so nothing can be heard even if it plays). */
#define _POSIX_C_SOURCE 200809L
#include "host_output.h"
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

/* The game updates its sound once a frame, after drawing it, and that
   update renders the whole time since the last one (port/sound/README.md);
   this does the same with numbered frames. */
static void passes(unsigned long total, const char *lengths)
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
        numbered(sent, frames - sent);
        sent = frames;
        ++count;
    }
    printf("PASSES %lu %lu\n", count, late_us);
    printf("SENT %lu\n", sent);
}

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "silent")) {
        silent = 1;
        --argc;
        ++argv;
    }
    if (argc < 2) {
        printf("usage: outputs_test [silent] replay FILE [paced] | burst FRAMES | gap | passes FRAMES MS,...\n");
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
        passes(strtoul(argv[2], NULL, 10), argv[3]);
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
    printf("DONE\n");
    return ok ? 0 : 2;
}
