/* A wave file that cannot be opened for a while, for test_clock.py: a device
   records a block, the next one finds a folder in the file's place, and the
   third finds the file again and has to go on behind the first one's block.
   Prints OPENED with a 1 or a 0 for each of the three, then DONE. */
#define _GNU_SOURCE
#include "wave_file.h"
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

enum { block_frames = 256 };

/* Records one stereo block with VALUE in every sample.
   Returns 1 if the file opens and the whole block is written, otherwise 0. */
static int record(const char *path, int16_t value)
{
    const struct sound_sink *sink = NULL;
    int16_t samples[2 * block_frames];
    for (unsigned i = 0; i < 2 * block_frames; ++i)
        samples[i] = value;
    sound_wave_open(path, 2, &sink);
    if (!sink)
        return 0;
    int written = sink->write(samples, block_frames);
    sink->close();
    return written;
}

int main(int argc, char **argv)
{
    if (argc != 3) {
        printf("usage: wave_file_test FILE NAME_TO_KEEP_IT_UNDER\n");
        return 2;
    }
    const char *file = argv[1], *aside = argv[2];
    int first = record(file, 1);
    if (rename(file, aside) || mkdir(file, 0777))
        return 1;
    int second = record(file, 2);
    if (rmdir(file) || rename(aside, file))
        return 1;
    int third = record(file, 3);
    printf("OPENED %d %d %d\nDONE\n", first, second, third);
    return 0;
}
