/* The planar vector type, its length, and the scaling to unit length. */

#ifndef VECTOR_MAGNITUDES_H
#define VECTOR_MAGNITUDES_H

#include "normalize3d.h"

enum { k_vector2f_component_count = 2 };

/* A planar direction or displacement. Steering and path tests use i and j for the two horizontal axes. */
union vector2f
{
	real n[k_vector2f_component_count];
	struct
	{
		real i;
		real j;
	};
	point2f xy; /* Both components as a point. */
};

/* The line through all points p with dot(n, p) == d. */
struct plane2f
{
	vector2f n;
	real d;
};

inline real magnitude2d(vector2f const *vector)
{
	return (real)sqrt(vector->i * vector->i + vector->j * vector->j);
}

/* Returns the original length and scales the vector to unit length. A vector shorter than 0.0001
   stays unchanged and returns 0. */
inline real normalize2d_fast(vector2f *vector)
{
	real magnitude = magnitude2d(vector);

	if (fabs(magnitude) < k_minimum_normalizable_length)
		return 0.0f;

	real scale = 1.0f / magnitude;

	vector->i *= scale;
	vector->j *= scale;
	return magnitude;
}

#endif
