// @flags /O2 /arch:SSE /Gr
/* sound_driver_apply_channel_effects varies filter and modulation settings for each channel.
   The interpolation can extend past either bound before the fixed and random offsets are added. */

#include "base_definitions.h"
#include "interpolate_linear.h"
#include "sound_random_parameters.h"

/* Each 16-byte parameter gives the maximum random change in either direction as variation. */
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
	*seed = *seed * 0x19660d + 0x3c6ef35f;	/* the step of random_next */
	return lower + (upper - lower) * ((real)(*seed >> 16) * (1.0f / 65535.0f));
}

// Interpolates between the bounds and adds the fixed offset and a random variation. Each call advances the
// seed once, so the same starting seed gives a group of parameters the same values again.
// @retail 0x219880
real sound_evaluate_random_parameter(s_sound_random_parameter const *parameter, dword *seed, real interpolation)
{
	real value = interpolate_linear(parameter->lower, parameter->upper, interpolation);

	real random = sound_random_range(seed, -parameter->variation, parameter->variation);

	return random + parameter->offset + value;
}
