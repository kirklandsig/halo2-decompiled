#ifndef VECTOR_ANGLES_H
#define VECTOR_ANGLES_H

/* Makes a unit direction from a yaw and a pitch in radians. Yaw 0 is the x axis and grows counterclockwise;
   a positive pitch points up. */

#include "real_math_types.h"

__forceinline void direction_from_angles(vector3f *direction, real yaw, real pitch)
{
#if GAME_BUILD
	/* the PC version keeps the cosine unrounded, as the original's floating point unit does */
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
