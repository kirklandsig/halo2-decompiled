/* Sample sink shared by the mixer and optional native outputs: stereo, or
   six speakers when HALO2_PORT_SOUND_CHANNELS=6. */
#ifndef PORT_SOUND_OUTPUT_H
#define PORT_SOUND_OUTPUT_H

#include <stdint.h>

/* A frame holds sound_output_channels() samples: the stereo pair, or the
   six speakers in this order (the wave format's own order for them). */
enum { sound_output_rate = 48000 };
enum { speaker_front_left, speaker_front_right, speaker_centre, speaker_low, speaker_rear_left, speaker_rear_right,
       sound_output_most = 6 };

struct sound_sink {
    int (*write)(const int16_t *frames, unsigned count);
    void (*close)(void);
};

void sound_output_open(void);
unsigned sound_output_channels(void); /* 2 or 6, set by sound_output_open */
int sound_output_active(void);
int sound_output_live(void); /* a host output, which plays on the host's clock */
/* How many frames behind the mixer the host plays: the sound mixed now is
   heard so much later (0 for a wave file and for silence, where nobody waits
   for a host). For what has to be seen as its sound is heard, a film's
   pictures (port/library/movie.c). Any thread may ask. */
unsigned sound_output_behind(void);
void sound_output_write(const int16_t *frames, unsigned count);
void sound_output_close(void);
const struct sound_sink *sound_host_open(const char *name);

#endif
