/* A stand-in for the host's music decoder, for test.py's "music" part: the
   calls music_linux.c finds in the system's decoding library or, built for
   Windows, the one call music_windows.c finds and the two objects behind
   it. It decodes nothing: a block's first four bytes are its number N and
   it stands for 2,048 pairs, pair K holding (2048 N + K) % 30000 + 1 on
   the left and the same below zero on the right. As a real decoder does,
   it gives a block's sound only when the next one comes, or at the end.
   A block whose fifth byte is 255 is refused.

   MUSIC_STAND_IN_RECORD names a file that gets a line for each decoder
   opened, with what it was told, and for each one closed;
   MUSIC_STAND_IN_ONLY (Linux) names the one file, by the end of its path,
   that has a decoder for the music: any other copy of the stand-in then
   has none, as some distributions build theirs; MUSIC_STAND_IN_KIND (Linux) the kind of samples it gives: 1 and 3 are
   16-bit and float with the channels together, 6 and 8 with them apart. */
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
