/* POINT2F_NORMALIZE.H: a planar point scaled, and made unit length through
   that scale; src/unit_actions.cpp (unit_action_face_aim) and src/actor_forward_flight.cpp
   (actor_update_forward_flight) share them, so they live here. The vector2f pair is in
   vector2f_normalize.h. */

#ifndef POINT2F_NORMALIZE_H
#define POINT2F_NORMALIZE_H

#include "base_definitions.h"
#include "real_math_types.h"
#include <math.h>

/* v scaled by s into result (v and result may be the same point): the planar
   counterpart of vector3f_scale */
PRIVATE inline point2f *planar_scale(point2f const *v, real s, point2f *result)
{
	result->x = s * v->x;
	result->y = s * v->y;
	return result;
}

/* scales v to unit length and returns its old length, or 0 for a vector too
   short to normalize: the planar counterpart of normalize3d */
PRIVATE inline real planar_normalize(point2f *v)
{
	real m = (real)sqrt(v->x * v->x + v->y * v->y);
	if (!(fabs(m) < 0.0001f))
		planar_scale(v, 1.f / m, v);
	else
		m = 0.f;
	return m;
}

#endif
