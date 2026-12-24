// @flags /O2 /arch:SSE /Gr
/* How loud a sound is: by its distance, and at each speaker by the direction it comes from. */

#include "base_definitions.h"
#include "real_math_types.h"
#include <math.h>

real real_inverse_lerp_clamped(real a, real b, real c, bool flag);

// Returns the gain of a sound at the distance c, from 0 to 1. It is 1 up to the minimum distance a, then
// falls with the distance, and reaches 0 at the maximum distance b.
// @retail 0x192d70
real sound_distance_get_gain(real a, real b, real c)
{
	real pre_ratio_scale = real_inverse_lerp_clamped(b, a, c, false);
	real maximum = c;

	if (a > maximum)
		maximum = a;

	return pre_ratio_scale * (a / maximum);
}

/* The directions of the five speakers: front left, front right, back left, back right and center. The center
   one is shorter than the others. */
static point3f const g_sound_speaker_direction_table[5] =
{
	{ 0.7071067690849304f, 0.7071067690849304f, 0.0f },
	{ 0.7071067690849304f, -0.7071067690849304f, 0.0f },
	{ -0.7071067690849304f, 0.7071067690849304f, 0.0f },
	{ -0.7071067690849304f, -0.7071067690849304f, 0.0f },
	{ 0.7071067690849304f, 0.0f, 0.0f },
};

// Returns the gain of one of the five speakers for a sound from a direction, or 1 for any other speaker
// number. With linear set it is 1 minus the square of half the distance d between the ends of the two
// directions, and otherwise exp(-0.2 * 2^d).
// @retail 0x192b90
real sound_speaker_get_gain(point3f const *direction, long speaker, bool linear)
{
	real attenuation = 0.0f;
	long clamped = speaker < 0 ? 0 : (speaker > 4 ? 4 : speaker);

	if (clamped == speaker)
	{
		vector3f delta;

		if (linear)
		{
			real x = (direction->x - g_sound_speaker_direction_table[speaker].x) * 0.5f;
			real y = (direction->y - g_sound_speaker_direction_table[speaker].y) * 0.5f;
			real z = (direction->z - g_sound_speaker_direction_table[speaker].z) * 0.5f;
			attenuation = (z * z + y * y) + x * x;
			if (attenuation < 0.0f)
				attenuation = 0.0f;
			else if (attenuation > 1.0f)
				attenuation = 1.0f;
		}
		else
		{
			real distance;

			delta.i = direction->x - g_sound_speaker_direction_table[speaker].x;
			delta.j = direction->y - g_sound_speaker_direction_table[speaker].y;
			delta.k = direction->z - g_sound_speaker_direction_table[speaker].z;
			distance = (real)sqrt(length_sq3f(&delta));
			attenuation = 1.0f - (real)exp((real)pow(2.0, (double)distance) * -0.2f);
		}
	}

	return 1.0f - attenuation;
}

// Gets the gains of the front left, front right, back left and back right speakers for a sound from a
// direction. The last value is stored on its own to match the original's code.
// @retail 0x192ce0
void sound_get_four_speaker_gains(point3f const *direction, real *gains, bool linear)
{
	real values[5];
	long i;

	for (i = 0; i < 4; i++)
		values[i] = sound_speaker_get_gain(direction, i, linear);

	for (i = 0; i < 3; i++)
		gains[i] = values[i];
	return (void)(gains[3] = values[3]);
}

// The same for all five speakers. The center one comes last.
// @retail 0x192d40
void sound_get_five_speaker_gains(point3f const *direction, real *gains, bool linear)
{
	long i;

	for (i = 0; i < 5; i++)
		gains[i] = sound_speaker_get_gain(direction, i, linear);
}