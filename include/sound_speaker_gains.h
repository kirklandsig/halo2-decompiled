/* How loud a sound is: by its distance, and at each speaker by the direction it comes from. */

#ifndef SOUND_SPEAKER_GAINS_H
#define SOUND_SPEAKER_GAINS_H

#include "base_definitions.h"

union point3f;

/* For a positive minimum a and a maximum b at least 0.0001 higher, gain is 1 up to a and 0 from b on.
   Between them the linear fade is multiplied by a / c, where c is the distance. */
real __fastcall sound_distance_get_gain(real a, real b, real c);

/* Speakers 0 through 4 use the distance d between the tips of the sound and speaker vectors. With linear
   set, gain is 1 - (d / 2)^2 clamped to [0, 1]. Otherwise it is exp(-0.2 * 2^d). Other speaker numbers
   give a gain of 1. */
real __fastcall sound_speaker_get_gain(point3f const *direction, long speaker, bool linear);

void __fastcall sound_get_four_speaker_gains(point3f const *direction, real *gains, bool linear);

/* The same for all five speakers. The center one comes last. */
void __fastcall sound_get_five_speaker_gains(point3f const *direction, real *gains, bool linear);

#endif
