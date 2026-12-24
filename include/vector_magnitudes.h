/* VECTOR_MAGNITUDES.H: 2d vector type */

#ifndef VECTOR_MAGNITUDES_H
#define VECTOR_MAGNITUDES_H

#include "real_math_types.h"
#include <math.h>

union vector2f
{
	real n[2];
	struct { real i, j; };
};

/* the length of a 2-D vector, and the vector made unit length (0 when it is
   shorter than 0.0001); src/actor_behavior_formation.cpp and src/actor_targeting.cpp
   share them, so they live here */
inline real magnitude2d(vector2f const *v)
{
	return (real)sqrt(v->i * v->i + v->j * v->j);
}

inline real normalize2d_fast(vector2f *v)
{
	real magnitude = magnitude2d(v);

	if (fabs(magnitude) < 0.0001f)
		return 0.0f;

	real scale = 1.0f / magnitude;

	v->i *= scale;
	v->j *= scale;
	return magnitude;
}

#endif
