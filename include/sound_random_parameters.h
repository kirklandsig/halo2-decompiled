/* sound_driver_apply_channel_effects varies filter and modulation settings for each channel. */

#ifndef SOUND_RANDOM_PARAMETERS_H
#define SOUND_RANDOM_PARAMETERS_H

#include "base_definitions.h"

struct s_sound_random_parameter;

/* Interpolates between the bounds and adds the fixed offset and a random variation. Each call advances the
   seed once, so the same starting seed gives a group of parameters the same values again. */
real __fastcall sound_evaluate_random_parameter(
	s_sound_random_parameter const *parameter, dword *seed, real interpolation);

#endif
