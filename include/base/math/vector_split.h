/* Splits a vector into its part along a unit normal and the part perpendicular to it. */

#ifndef VECTOR_SPLIT_H
#define VECTOR_SPLIT_H

#include "real_math_types.h"

/* Splits vector into along, the part parallel to the unit normal, and rest, the perpendicular part.
   The function writes along first, so along must be separate from vector and rest.
   rest may be vector itself. */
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
