/* Where the mixer's frames go: a wave file, a host output or nothing. */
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
int sound_output_active(void);        /* the frames go somewhere */
int sound_output_live(void);          /* to a sound card, at its own pace, or to one that is waited for; a wave file has no pace */
/* How many frames behind the mixer the host plays: the sound mixed now is
   heard so much later (0 for a wave file and for silence, where nobody waits
   for a host). For what has to be seen as its sound is heard, a film's
   pictures (port/library/movie.c). Any thread may ask. */
unsigned sound_output_behind(void);
/* A failed write closes the output. */
void sound_output_write(const int16_t *frames, unsigned count); /* an output that fails is closed, and it is said */
void sound_output_close(void);

#endif
