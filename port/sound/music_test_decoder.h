/* What the two stand-ins for the system's music decoder share, for test.py's
   "music" (test_music.py): music_test_linux.c has the calls that music_linux.c
   finds in the system's decoding library, music_test_windows.c the one call
   that music_windows.c finds and the two objects behind it.

   They decode nothing. A block's first four bytes are its number N, and it
   stands for 2,048 pairs, pair K holding (2048 N + K) % 30000 + 1 on the left
   and the same below zero on the right. As a real decoder does, they give a
   block's sound only when the next one comes, or at the end. A block whose
   fifth byte is 255 is refused.

   The settings, in the environment:

   MUSIC_STAND_IN_RECORD=FILE   gets a line for each decoder opened, with what it
       was told, and one for each closed
   MUSIC_STAND_IN_REFUSE=1      no decoder takes the music
   and on Linux:
   MUSIC_STAND_IN_ONLY=END      only the copy of the stand-in whose path ends so
       has a decoder for the music. Some distributions build theirs without
   MUSIC_STAND_IN_KIND=N        the samples it gives: 1 and 3 are 16-bit and float
       with the channels together, 6 and 8 (as without it) with them apart
   MUSIC_STAND_IN_OLDER=1       it takes the number of channels, as the library's
       older versions do, and not their layout */
#ifndef PORT_SOUND_MUSIC_TEST_DECODER_H
#define PORT_SOUND_MUSIC_TEST_DECODER_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bytes.h"

enum { block_pairs = 2048, settings_bytes = 10 };

static FILE *record(void)
{
    const char *path = getenv("MUSIC_STAND_IN_RECORD");
    return path ? fopen(path, "ab") : NULL;
}

static void record_open(int channels, int rate, int bytes_a_second, int block, const uint8_t *settings)
{
    FILE *file = record();
    if (!file)
        return;
    fprintf(file, "open %d %d %d %d ", channels, rate, bytes_a_second, block);
    for (int i = 0; i < settings_bytes; ++i)
        fprintf(file, "%02x", settings[i]);
    fprintf(file, "\n");
    fclose(file);
}

static void record_close(void)
{
    FILE *file = record();
    if (!file)
        return;
    fprintf(file, "close\n");
    fclose(file);
}

static int value(unsigned number, unsigned pair, int channel)
{
    int sample = (int)((number * block_pairs + pair) % 30000) + 1;
    return channel ? -sample : sample;
}

#endif
