/* The lengths of vectors and their scaling to unit length, and the planar vector type. */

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

/* The length of a vector in space and the squared distance between two points. */
real __fastcall magnitude3d(vector3f const *vector);
real __fastcall distance_sq3f(point3f const *first, point3f const *second);

/* Scales the vector to length 1 and returns its old length. A vector shorter than 0.0001 is kept and gives
   0. */
real __fastcall vector3f_normalize_get_length(vector3f *vector);

/* Turns vector, in the plane of both, until it is perpendicular to axis, and scales it to length 1. The
   result is that of vector3f_normalize_get_length, 0 when the two are parallel. */
real __fastcall vector3f_make_perpendicular_to_axis(vector3f const *axis, vector3f *vector);

/* Returns the old length. Below 0.0001, copies fallback into vector and returns zero. */
real __fastcall vector3f_normalize_or_default(vector3f *vector, vector3f const *fallback);

#endif
