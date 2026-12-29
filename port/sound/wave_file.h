/* The output into a wave file (wave_file.c). The Windows output has the same
   identifier of plain samples in its extended format. */
#ifndef PORT_SOUND_WAVE_FILE_H
#define PORT_SOUND_WAVE_FILE_H

#include "output.h"

static const unsigned char sound_pcm_id[16] = {1, 0, 0, 0, 0, 0, 0x10, 0, 0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71};

extern const struct sound_sink sound_wave_sink;
/* Opens PATH for WIDTH channels and puts the output into SINK, which stays as it is when that fails.
   If this run's last recording had the same path and width and its file opens again, the new one goes
   on behind it. Otherwise the file starts anew. */
void sound_wave_open(const char *path, unsigned width, const struct sound_sink **sink);

#endif
