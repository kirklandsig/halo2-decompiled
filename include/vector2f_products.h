/* VECTOR2F_PRODUCTS.H: the dot and cross products of two 2-D vectors;
   src/actor_behavior_formation.cpp, src/actor_targeting.cpp and src/path_sector_traces.cpp
   share them, so they live here */

#ifndef VECTOR2F_PRODUCTS_H
#define VECTOR2F_PRODUCTS_H

#include "vector_magnitudes.h"

/* a . b */
static inline real dot_product2d(vector2f const *a, vector2f const *b)
{
	return a->i * b->i + a->j * b->j;
}

/* a . b summed one component at a time: the i product is added first, where the one-expression
   dot_product2d adds the j product first (actor_get_path_speed_scale's velocity dot and
   actor_update_forward_flight's turn dot) */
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

/* turns a 2-D vector counterclockwise by the angle whose sine and cosine are given
   (new_hud_apply_widget_transform and biped_update_facing expand it) */
static inline void rotate2d(point2f *vector, real sine, real cosine)
{
	real y = vector->x * sine + vector->y * cosine;

	vector->x = cosine * vector->x - sine * vector->y;
	vector->y = y;
}

#endif
