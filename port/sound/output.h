/* Stereo sample sink shared by the mixer and optional native outputs. */
#ifndef PORT_SOUND_OUTPUT_H
#define PORT_SOUND_OUTPUT_H

#include <stdint.h>

enum { sound_output_rate = 48000 };

struct sound_sink {
    int (*write)(const int16_t *stereo, unsigned frames);
    void (*close)(void);
};

void sound_output_open(void);
int sound_output_active(void);
int sound_output_live(void); /* a host output, which plays on the host's clock */
void sound_output_write(const int16_t *stereo, unsigned frames);
void sound_output_close(void);
const struct sound_sink *sound_host_open(const char *name);

#endif
