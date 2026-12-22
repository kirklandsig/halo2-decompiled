/* INTERPOLATE_LINEAR.H: a value between two others (src/unknown_124f90.cpp and src/unknown_219880.cpp) */

#ifndef INTERPOLATE_LINEAR_H
#define INTERPOLATE_LINEAR_H

#include "unknown_11c920.h"

/* the value a fraction of the way from lower to upper */
static inline real interpolate_linear(real lower, real upper, real interpolation)
{
	return lower + (upper - lower) * interpolation;
}

#endif
