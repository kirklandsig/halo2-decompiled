/* The output into a wave file (wave_file.c). The Windows output has the same
   identifier of plain samples in its extended format. */
#ifndef PORT_SOUND_WAVE_FILE_H
#define PORT_SOUND_WAVE_FILE_H

#include "output.h"

static const unsigned char sound_pcm_id[16] = {1, 0, 0, 0, 0, 0, 0x10, 0, 0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71};

extern const struct sound_sink sound_wave_sink;
/* Opens PATH for WIDTH channels and puts the output in SINK.
   On failure SINK stays as it is. The recording resumes at the saved
   sample byte count if the path and width match this run's last recording,
   the path takes fewer than 1,024 bytes before its terminating zero
   and the file reopens. Otherwise a new recording starts at the beginning
   of the file. Opening a new file resets the count even if writing its
   header fails. */
void sound_wave_open(const char *path, unsigned width, const struct sound_sink **sink);

#endif
