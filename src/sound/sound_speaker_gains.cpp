// @flags /O2 /arch:SSE /Gr
/* How loud a sound is: by its distance, and at each speaker by the direction it comes from. */

#include "base_definitions.h"
#include "real_math_types.h"
#include <math.h>
#include "sound_speaker_gains.h"
#include "clamped_inverse_lerp.h"

#define k_speaker_axis_component 0.70710677f

// Returns the gain of a sound at a distance. For a positive minimum and a maximum at least 0.0001 higher, it is 1 up
// to the minimum and 0 from the maximum on. Between them the linear fade is multiplied by minimum / distance.
// @retail 0x192d70
real sound_distance_get_gain(real minimum, real maximum, real distance)
{
	real pre_ratio_scale = real_inverse_lerp_clamped(maximum, minimum, distance, false);
	real divisor = distance;

	if (minimum > divisor)
		divisor = minimum;

	return pre_ratio_scale * (minimum / divisor);
}

// The four corners lie on the unit circle. The center uses only the forward component.
static point3f const g_sound_speaker_direction_table[k_sound_speaker_count] =
{
	{ k_speaker_axis_component, k_speaker_axis_component, 0.0f },
	{ k_speaker_axis_component, -k_speaker_axis_component, 0.0f },
	{ -k_speaker_axis_component, k_speaker_axis_component, 0.0f },
	{ -k_speaker_axis_component, -k_speaker_axis_component, 0.0f },
	{ k_speaker_axis_component, 0.0f, 0.0f },
};

// Gets one speaker's gain from the sound's direction in listener coordinates.
// The distance d is between the tips of the sound and speaker direction vectors.
// With use_squared_distance set, gain is 1 - (d / 2)^2 clamped to [0, 1]. Otherwise it is exp(-0.2 * 2^d).
// An invalid speaker number gives full gain.
// @retail 0x192b90
real sound_speaker_get_gain(point3f const *direction, long speaker, bool use_squared_distance)
{
	real attenuation = 0.0f;
	long clamped = speaker < 0 ? 0 : (speaker > k_sound_speaker_count - 1 ? k_sound_speaker_count - 1 : speaker);

	if (clamped == speaker)
	{
		vector3f delta;

		if (use_squared_distance)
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

// Gets the speaker gains for a sound from a given direction, in front left, front right, rear left and
// rear right order. The last value is stored on its own to match the original's code.
// @retail 0x192ce0
void sound_get_four_speaker_gains(point3f const *direction, real *gains, bool use_squared_distance)
{
	real speaker_gains[k_sound_speaker_count];
	long i;

	for (i = 0; i < k_sound_corner_speaker_count; i++)
		speaker_gains[i] = sound_speaker_get_gain(direction, i, use_squared_distance);

	for (i = 0; i < (long)_sound_speaker_rear_right; i++)
		gains[i] = speaker_gains[i];
	return (void)(gains[_sound_speaker_rear_right] = speaker_gains[_sound_speaker_rear_right]);
}

// Gets the speaker gains for a sound from a given direction, in front left, front right, rear left, rear right and
// center order.
// @retail 0x192d40
void sound_get_five_speaker_gains(point3f const *direction, real *gains, bool use_squared_distance)
{
	long i;

	for (i = 0; i < k_sound_speaker_count; i++)
		gains[i] = sound_speaker_get_gain(direction, i, use_squared_distance);
}
