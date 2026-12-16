/* The driver of test.py's host outputs part: it opens the output the
   environment selects as the mixer does, writes a stream through it in the
   mixer's blocks of at most 256 frames, closes it, and prints what it saw.
   Built for Linux and as a Windows program. Its modes:
     replay FILE [paced]  the frames of a stereo wave file (the mixer's own
                          output), all at once or at the rate they play
     burst FRAMES         numbered frames, all at once
     gap [FRAMES]         two numbered spans with a 300 ms gap, 4800 frames by default
     refill [FRAMES]      the same gap and a final write to observe a failed refill
   A numbered frame i holds i's low 15 bits on the left, the rest on the right. */
#define _POSIX_C_SOURCE 200809L
#include "host_output.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { block = 256 };

static unsigned long writes, longest_us;
static int stopped;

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
    if (stopped || !sound_output_active())
        return;
    uint64_t start = now_us();
    sound_output_write(stereo, frames);
    unsigned long took = (unsigned long)(now_us() - start);
    if (took > longest_us)
        longest_us = took;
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

int main(int argc, char **argv)
{
    if (argc < 2) {
        printf("usage: outputs_test replay FILE [paced] | burst FRAMES | gap [FRAMES] | refill [FRAMES]\n");
        return 2;
    }
    sound_output_open();
    printf("ACTIVE %d\n", sound_output_active());
    int ok = 1;
    if (!strcmp(argv[1], "replay") && argc > 2)
        ok = replay(argv[2], argc > 3 && !strcmp(argv[3], "paced"));
    else if (!strcmp(argv[1], "burst") && argc > 2)
        numbered(0, strtoul(argv[2], NULL, 10));
    else if (!strcmp(argv[1], "gap") || !strcmp(argv[1], "refill")) {
        unsigned long span = argc > 2 ? strtoul(argv[2], NULL, 10) : 4800;
        numbered(0, span);
        sleep_us(300000);
        numbered(span, span);
        if (!strcmp(argv[1], "refill")) {
            sleep_us(300000);
            numbered(2 * span, 1);
        }
    } else
        ok = 0;
    printf("WRITES %lu %lu\n", writes, longest_us);
    if (stopped)
        printf("STOPPED\n");
    sound_output_close();
    printf("DONE\n");
    return ok ? 0 : 2;
}
