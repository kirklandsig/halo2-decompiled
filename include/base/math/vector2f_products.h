/* The dot and cross products of two planar vectors, and the rotation of one by an angle. */

#ifndef VECTOR2F_PRODUCTS_H
#define VECTOR2F_PRODUCTS_H

#include "vector_magnitudes.h"

static inline real dot_product2d(vector2f const *first, vector2f const *second)
{
	return first->i * second->i + first->j * second->j;
}

/* Returns the dot product of two planar vectors. Accumulates the i product before the j product
   to match the original's code. */
static inline real dot_product2d_stepwise(vector2f const *first, vector2f const *second)
{
	real dot = first->i * second->i;

	dot += first->j * second->j;
	return dot;
}

/* Returns the z component of the cross product of first and second. It is positive when the turn from first
   to second is counterclockwise and under 180 degrees. */
static inline real cross_product2d(vector2f const *first, vector2f const *second)
{
	return first->i * second->j - first->j * second->i;
}

/* Rotates in place using the supplied sine and cosine. Positive angles turn counterclockwise. */
static inline void rotate2d(point2f *vector, real sine, real cosine)
{
	real y = vector->x * sine + vector->y * cosine;

	vector->x = cosine * vector->x - sine * vector->y;
	vector->y = y;
}

#endif
