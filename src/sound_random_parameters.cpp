// @flags /O2 /arch:SSE /Gr
/* sound_driver_apply_channel_effects varies filter and modulation settings for each channel.
   The interpolation can extend past either bound before the fixed and random offsets are added. */

#include "base_definitions.h"
#include "interpolate_linear.h"
#include "globals.h"
#include "sound_random_parameters.h"

/* Variation is the maximum random change in either direction. */
struct s_sound_random_parameter
{
	real lower;
	real upper;
	real offset;
	real variation;
};

/* Advances the seed and maps its upper 16 bits to the range, both bounds included. */
static inline real sound_random_range(dword *seed, real lower, real upper)
{
	// Calling random_next inside the interpolation changes the generated code.
	*seed = *seed * k_random_multiplier + k_random_increment;
	return lower + (upper - lower) * ((real)(*seed >> k_random_result_shift) * (1.0f / 65535.0f));
}

// Interpolates between the bounds and adds the fixed offset and a random variation. Each call advances
// the seed once. Repeating the sequence from the same seed keeps the random offsets as interpolation changes.
// @retail 0x219880
real sound_evaluate_random_parameter(s_sound_random_parameter const *parameter, dword *seed, real interpolation)
{
	real interpolated = interpolate_linear(parameter->lower, parameter->upper, interpolation);
	real variation = sound_random_range(seed, -parameter->variation, parameter->variation);

	return variation + parameter->offset + interpolated;
}
