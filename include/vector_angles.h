/* Makes a unit direction from yaw and pitch in radians. At zero pitch, yaw starts on the positive
   x axis and increases counterclockwise. Positive pitch tilts the direction up. */

#ifndef VECTOR_ANGLES_H
#define VECTOR_ANGLES_H

#include "real_math_types.h"

__forceinline void direction_from_angles(vector3f *direction, real yaw, real pitch)
{
#if GAME_BUILD
	/* The PC version keeps the cosine in double precision to avoid rounding before multiplication. */
	double cosine = cos(pitch);
	direction->i = (real)(cos(yaw) * cosine);
	direction->j = (real)(sin(yaw) * cosine);
#else
	real cosine = (real)cos(pitch);
	direction->i = (real)cos(yaw) * cosine;
	direction->j = (real)sin(yaw) * cosine;
#endif
	direction->k = (real)sin(pitch);
}

#endif
