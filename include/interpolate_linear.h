/* Sound playback uses linear interpolation to blend listener positions and vary sound parameters.
   Fractions outside 0 to 1 extend the line past the endpoints. */

#ifndef INTERPOLATE_LINEAR_H
#define INTERPOLATE_LINEAR_H

#include "base_definitions.h"

/* The result goes from first to second as interpolation goes from zero to one. */
static inline real interpolate_linear(real first, real second, real interpolation)
{
	return first + (second - first) * interpolation;
}

#endif
