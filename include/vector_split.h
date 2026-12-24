/* VECTOR_SPLIT.H: a vector taken apart along a unit normal (shared by projectile_resolve_collision and
   object_shadow_bounds_extend) */

#ifndef VECTOR_SPLIT_H
#define VECTOR_SPLIT_H

#include "real_math_types.h"

/* along: the part of vector along the unit normal; rest: what is left of it, perpendicular to the normal */
static inline void vector3f_split_by_normal(vector3f const *vector, vector3f const *normal, vector3f *rest,
	vector3f *along)
{
	real distance = dot3f(vector, normal);

	along->i = distance * normal->i;
	along->j = distance * normal->j;
	along->k = distance * normal->k;
	rest->i = vector->i - along->i;
	rest->j = vector->j - along->j;
	rest->k = vector->k - along->k;
}

#endif
