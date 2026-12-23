/* VECTOR_SPLIT.H: a vector taken apart along a unit normal (shared by 0xfaa60 and 0x31f50) */

#ifndef VECTOR_SPLIT_H
#define VECTOR_SPLIT_H

#include "unknown_0259d0.h"

/* along: the part of vector along the unit normal; rest: what is left of it, perpendicular to the normal */
static inline void vector3f_split_by_normal(vector3f const *vector, vector3f const *normal, vector3f *rest,
	vector3f *along)
{
	real distance = basis_dot_xzy(vector, normal);

	vector3f_scale(normal, distance, along);
	vector3d_from_points3d((point3f const *)along, (point3f const *)vector, rest);
}

#endif
