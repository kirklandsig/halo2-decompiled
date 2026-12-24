#ifndef VECTOR_ANGLES_H
#define VECTOR_ANGLES_H

/* a unit direction from a yaw and a pitch, as the game's callers inline it */

#include "real_math_types.h"

__forceinline void direction_from_angles(vector3f *direction, real yaw, real pitch)
{
#if GAME_BUILD
	double cosine = cos(pitch); /* unrounded, as on retail's float unit */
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
