/* Sound playback uses linear interpolation to blend listener positions and vary sound parameters.
   Fractions outside 0 to 1 extend the line past the endpoints. */

#ifndef INTERPOLATE_LINEAR_H
#define INTERPOLATE_LINEAR_H

#include "base_definitions.h"

static inline real interpolate_linear(real lower, real upper, real interpolation)
{
	return lower + (upper - lower) * interpolation;
}

#endif
