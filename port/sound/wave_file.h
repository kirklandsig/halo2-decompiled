/* The wave file and the Windows device use the same PCM subformat. */
#ifndef PORT_SOUND_WAVE_FILE_H
#define PORT_SOUND_WAVE_FILE_H

#include "output.h"

static const unsigned char sound_pcm_id[16] = {1, 0, 0, 0, 0, 0, 0x10, 0, 0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71};

extern const struct sound_sink sound_wave_sink;
void sound_wave_open(const char *path, unsigned width, const struct sound_sink **sink);

#endif
