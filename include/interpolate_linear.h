/* INTERPOLATE_LINEAR.H: a value between two others (src/sound_playback.cpp and src/sound_random_parameters.cpp) */

#ifndef INTERPOLATE_LINEAR_H
#define INTERPOLATE_LINEAR_H

#include "base_definitions.h"

/* the value a fraction of the way from lower to upper */
static inline real interpolate_linear(real lower, real upper, real interpolation)
{
	return lower + (upper - lower) * interpolation;
}

#endif
