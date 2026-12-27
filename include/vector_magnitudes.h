/* Defines planar vectors and lines. Provides functions to measure vector lengths and squared
   distances, scale vectors to unit length and make a vector perpendicular to an axis. */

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

/* Returns the length of a planar vector. */
inline real magnitude2d(vector2f const *vector)
{
	return (real)sqrt(vector->i * vector->i + vector->j * vector->j);
}

/* Scales the vector to unit length and returns its original length. A vector shorter than 0.0001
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

/* Makes vector perpendicular to axis in the plane of the two inputs and scales it to unit length when possible.
   It crosses vector with axis, scales that product to unit length if its length is at least 0.0001,
   then crosses axis with the result. It returns the length of this second product before scaling it.
   That length equals the length of axis when the first product reaches unit length.
   If the second product is shorter than 0.0001, it stays unscaled and the function returns 0.
   Parallel inputs leave a zero vector and give 0. */
real __fastcall vector3f_make_perpendicular_to_axis(vector3f const *axis, vector3f *vector);

/* Scales the vector to unit length and returns its original length. For a length below 0.0001,
   copies fallback into vector and returns zero. */
real __fastcall vector3f_normalize_or_default(vector3f *vector, vector3f const *fallback);

#endif
