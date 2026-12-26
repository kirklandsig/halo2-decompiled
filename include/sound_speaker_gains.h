/* How loud a sound is: by its distance, and at each speaker by the direction it comes from. */

#ifndef SOUND_SPEAKER_GAINS_H
#define SOUND_SPEAKER_GAINS_H

#include "base_definitions.h"

union point3f;

/* The speakers, by their directions. */
enum e_sound_speaker
{
	_sound_speaker_front_left,
	_sound_speaker_front_right,
	_sound_speaker_rear_left,
	_sound_speaker_rear_right,
	_sound_speaker_center,
	k_sound_speaker_count,
	k_sound_corner_speaker_count = 4	/* without the center */
};

/* For a positive minimum and a maximum at least 0.0001 higher, gain is 1 up to the minimum and 0 from the
   maximum on. Between them the linear fade is multiplied by minimum / distance. */
real __fastcall sound_distance_get_gain(real minimum, real maximum, real distance);

/* The speakers use the distance d between the tips of the sound and speaker vectors. With linear
   set, gain is 1 - (d / 2)^2 clamped to [0, 1]. Otherwise it is exp(-0.2 * 2^d). Other speaker numbers
   give a gain of 1. */
real __fastcall sound_speaker_get_gain(point3f const *direction, long speaker, bool linear);

void __fastcall sound_get_four_speaker_gains(point3f const *direction, real *gains, bool linear);

/* The same for all five speakers. The center one comes last. */
void __fastcall sound_get_five_speaker_gains(point3f const *direction, real *gains, bool linear);

#endif
