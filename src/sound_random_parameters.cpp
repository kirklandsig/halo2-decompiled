// @flags /O2 /arch:SSE /Gr
/* SOUND_RANDOM_PARAMETERS.CPP: a randomized sound parameter: a value interpolated
   between two bounds, plus an offset and a random variation */

#include "base_definitions.h"
#include "interpolate_linear.h"

/* (16 bytes) */
struct s_sound_random_parameter
{
	real lower;
	real upper;
	real offset;
	real variation;
};

static inline real sound_random_range(dword *seed, real lower, real upper)
{
	*seed = *seed * 0x19660d + 0x3c6ef35f;
	return lower + (upper - lower) * ((real)(*seed >> 16) * (1.0f / 65535.0f));
}

// Interpolates between the bounds and adds the fixed offset and a random variation.
// @retail 0x219880
real sound_evaluate_random_parameter(s_sound_random_parameter const *parameter, dword *seed, real interpolation)
{
	real value = interpolate_linear(parameter->lower, parameter->upper, interpolation);

	real random = sound_random_range(seed, -parameter->variation, parameter->variation);

	return random + parameter->offset + value;
}
