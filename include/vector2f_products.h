/* The dot and cross products of two planar vectors, and the rotation of one by an angle. */

#ifndef VECTOR2F_PRODUCTS_H
#define VECTOR2F_PRODUCTS_H

#include "vector_magnitudes.h"

static inline real dot_product2d(vector2f const *a, vector2f const *b)
{
	return a->i * b->i + a->j * b->j;
}

/* The same dot product, summed one component at a time. Written this way to match the original's code, which
   in some places adds the i product first and in others, where dot_product2d is used, the j product. */
static inline real dot_product2d_stepwise(vector2f const *a, vector2f const *b)
{
	real dot = a->i * b->i;

	dot += a->j * b->j;
	return dot;
}

/* the z component of a x b (positive when b lies counterclockwise of a) */
static inline real cross_product2d(vector2f const *a, vector2f const *b)
{
	return a->i * b->j - a->j * b->i;
}

/* turns the vector counterclockwise, in place, by the angle whose sine and cosine are given */
static inline void rotate2d(point2f *vector, real sine, real cosine)
{
	real y = vector->x * sine + vector->y * cosine;

	vector->x = cosine * vector->x - sine * vector->y;
	vector->y = y;
}

#endif
