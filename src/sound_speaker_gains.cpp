#include "base_definitions.h"
#include "real_math_types.h"
#include <math.h>

// @flags /O2 /arch:SSE /Gr

/* SOUND_SPEAKER_GAINS.CPP: real helpers */

real real_inverse_lerp_clamped(real a, real b, real c, bool flag);

// Computes how loud a sound is at a distance, from its minimum and maximum distances.
// @retail 0x192d70
real sound_distance_get_gain(real a, real b, real c)
{
	real pre_ratio_scale = real_inverse_lerp_clamped(b, a, c, false);
	real maximum = c;

	if (a > maximum)
		maximum = a;

	return pre_ratio_scale * (a / maximum);
}

/* the five speaker directions: front left, front right, back left, back
   right and center */
static point3f const g_sound_speaker_direction_table[5] =
{
	{ 0.7071067690849304f, 0.7071067690849304f, 0.0f },
	{ 0.7071067690849304f, -0.7071067690849304f, 0.0f },
	{ -0.7071067690849304f, 0.7071067690849304f, 0.0f },
	{ -0.7071067690849304f, -0.7071067690849304f, 0.0f },
	{ 0.7071067690849304f, 0.0f, 0.0f },
};

// Computes how loud a sound from a direction is at one of the five speakers, from 0 to 1.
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

// Computes how loud a sound from a direction is at the two front and the two back speakers.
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

// Computes how loud a sound from a direction is at each of the five speakers, the center one included.
// @retail 0x192d40
void sound_get_five_speaker_gains(point3f const *direction, real *gains, bool linear)
{
	long i;

	for (i = 0; i < 5; i++)
		gains[i] = sound_speaker_get_gain(direction, i, linear);
}