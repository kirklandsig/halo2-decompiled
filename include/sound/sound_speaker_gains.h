/* Distance reduces the overall level of a sound. Its direction in listener space sets the gain at each speaker. */

#ifndef SOUND_SPEAKER_GAINS_H
#define SOUND_SPEAKER_GAINS_H

#include "base_definitions.h"

union point3f;

/* In listener coordinates, the four corner speakers lie on the horizontal unit circle.
   The center uses just the forward component of a front corner's direction. */
enum e_sound_speaker
{
	_sound_speaker_front_left,
	_sound_speaker_front_right,
	_sound_speaker_rear_left,
	_sound_speaker_rear_right,
	_sound_speaker_center,
	k_sound_speaker_count,
	k_sound_corner_speaker_count = _sound_speaker_center	/* without the center */
};

/* Returns the gain of a sound at a distance. For a positive minimum and a maximum at least 0.0001 higher, it is 1 up
   to the minimum and 0 from the maximum on. Between them the linear fade is multiplied by minimum / distance.
   If the bounds differ by less than 0.0001, the fade steps to zero at maximum. */
real __fastcall sound_distance_get_gain(real minimum, real maximum, real distance);

/* Returns one speaker's gain (e_sound_speaker) for a sound from a direction in listener coordinates, normally a unit
   vector. The gain falls with the distance d between the tips of the sound and speaker vectors. With
   use_squared_distance set, gain is 1 - (d / 2)^2 clamped to [0, 1]. Otherwise it is exp(-0.2 * 2^d).
   Other speaker numbers give a gain of 1. */
real __fastcall sound_speaker_get_gain(point3f const *direction, long speaker, bool use_squared_distance);

/* Write front left, front right, rear left and rear right gains in that order. */
void __fastcall sound_get_four_speaker_gains(point3f const *direction, real *gains, bool use_squared_distance);

/* Write front left, front right, rear left, rear right and center gains in that order. */
void __fastcall sound_get_five_speaker_gains(point3f const *direction, real *gains, bool use_squared_distance);

#endif
