/* What the two stand-ins for the system's music decoder share, for test.py's
   "music" (test_music.py): music_test_linux.c has the calls that music_linux.c
   finds in the system's decoding library, music_test_windows.c the one call
   that music_windows.c finds and the two objects behind it.

   They generate known samples without decoding the music. A block's first
   four bytes give its number N. Normally each block has 2,048 pairs. In pair K
   the first channel holds (2048 N + K) % 30000 + 1. A second channel holds
   its negative. For mono the port repeats the first channel on both sides.
   Each stand-in normally holds a block until it accepts the next one
   or reaches the end. If frames cannot cross block boundaries, the Linux
   stand-in marks the block ready at once. Both refuse a block whose
   fifth byte is 255 and keep the block they already hold.
   For the lead-in tests the Linux stand-in reserves numbers 100 to 104
   for silence, partial frames and several frames at once (music_test_linux.c).
   The Linux stand-in also skips the first two blocks unless flags2
   is set to +skip_manual or MUSIC_STAND_IN_OLDER is set.
   An empty block at the end, as music_linux.c sends it, brings the last
   one whole. When it is drained with NULL instead, that one plays at half strength.

   The settings, in the environment:

   MUSIC_STAND_IN_RECORD=FILE   gets a line for each decoder opened, with what it
       was told, and one for each closed
   MUSIC_STAND_IN_REFUSE=1      no decoder takes the music
   and on Windows:
   MUSIC_TEST_OTHER_THREAD=1    refuses a thread on which COM is not initialized,
       as Wine's decoder does. music_test.c reads this setting too
   and on Linux:
   MUSIC_STAND_IN_ONLY=END      only a copy whose path ends in END offers
       the decoder. Some distributions build the library without this decoder.
   MUSIC_STAND_IN_KIND=N        selects the sample format. With both channels
       in one array, 1 gives 16-bit integers and 3 gives floats. With a
       separate array for each channel, 6 gives 16-bit integers and 8 gives
       floats. The default is 8.
   MUSIC_STAND_IN_OLDER=1       it takes the number of channels, as the library's
       older versions do, and not their layout. It leaves nothing out at the
       start. Drained with NULL, it gives nothing for the block it holds */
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

static int known_sample(unsigned number, unsigned pair, int channel)
{
    int sample = (int)((number * block_pairs + pair) % 30000) + 1;
    return channel ? -sample : sample;
}

#endif
