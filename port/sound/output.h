/* Where the mixer's frames go: a wave file, a host output or nothing. */
#ifndef PORT_SOUND_OUTPUT_H
#define PORT_SOUND_OUTPUT_H

#include <stdint.h>

/* A frame holds sound_output_channels() samples: the stereo pair, or the
   six speakers in this order (the wave format's own order for them). */
enum { sound_output_rate = 48000 };
enum { speaker_front_left, speaker_front_right, speaker_center, speaker_low, speaker_rear_left, speaker_rear_right,
       sound_output_most_channels = 6 };

/* One place for the frames to go. write returns 1, or 0 when the output has
   failed: sound_output_write then closes it. */
struct sound_sink {
    int (*write)(const int16_t *frames, unsigned count);
    void (*close)(void);
};

void sound_output_open(void);
unsigned sound_output_channels(void); /* 2 or 6, set by sound_output_open */
int sound_output_active(void);        /* the frames go somewhere */
int sound_output_live(void);          /* 1 when the frames go to a sound card, at its own pace, or to one
                                         that is waited for. 0 for silence and for a wave file, which has no pace */
/* Returns the estimated delay from mixing to playback, in frames.
   A film uses it to show each picture when its sound is heard
   (port/library/movie.c). A queue waiting for a device still has a delay.
   A wave file or no output gives 0. Any thread may ask. */
unsigned sound_output_behind(void);
/* Writes COUNT frames. If the write fails, reports the failure and closes the output. */
void sound_output_write(const int16_t *frames, unsigned count);
void sound_output_close(void);

#endif
