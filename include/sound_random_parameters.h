/* sound_driver_apply_channel_effects varies filter and modulation settings for each channel. */

#ifndef SOUND_RANDOM_PARAMETERS_H
#define SOUND_RANDOM_PARAMETERS_H

#include "base_definitions.h"

#define k_maximum_random_word 65535.0f

/* Variation is the maximum random change in either direction. */
struct s_sound_random_parameter
{
	real lower;
	real upper;
	real offset;
	real variation;
};

/* Interpolate from lower to upper without clamping. Add the fixed offset and a random change
   from -variation through +variation. Advance the seed once, even for zero variation. */
real __fastcall sound_evaluate_random_parameter(
	s_sound_random_parameter const *parameter, dword *seed, real interpolation);

#endif
