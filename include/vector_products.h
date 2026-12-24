/* VECTOR_PRODUCTS.H: inline vector products and sums shared by several files */

#ifndef VECTOR_PRODUCTS_H
#define VECTOR_PRODUCTS_H

#include "real_math_types.h"

/* the cross product a x b; the subtracted product is written b first, which gives retail's loads in
   camera_observer_apply_effects */
static inline void cross3f(vector3f const *a, vector3f const *b, vector3f *result)
{
	result->i = a->j * b->k - b->j * a->k;
	result->j = a->k * b->i - b->k * a->i;
	result->k = a->i * b->j - b->i * a->j;
}

/* the cross product a x b, every component computed before the stores, so
   result may be either input */
static inline void cross3f_staged(vector3f const *a, vector3f const *b, vector3f *result)
{
	real k = a->i * b->j - a->j * b->i;
	real j = a->k * b->i - a->i * b->k;
	real i = a->j * b->k - a->k * b->j;

	result->i = i;
	result->j = j;
	result->k = k;
}

/* result = -vector (shared by light_shape_build_projections and particle_on_model_draw) */
static inline void vector3f_negate_ab(vector3f const *vector, vector3f *result)
{
	result->i = 0.0f - vector->i;
	result->j = 0.0f - vector->j;
	result->k = 0.0f - vector->k;
}

/* the dot product a . b summed i, then k, then j (the order vector3f_axes_are_orthonormal and
   character_physics_compute_support_normal sum it in) */
static __forceinline real basis_dot_xzy(vector3f const *a, vector3f const *b)
{
	real result = a->i * b->i;
	result += b->k * a->k;
	real side = a->j;
	side *= b->j;
	result += side;
	return result;
}

/* the dot product a . b summed k, then i, then j (the order render_queue_add_surface and lens_flare_draw_glow
   sum a depth along the camera's forward axis in) */
static __forceinline real dot3f_kij(vector3f const *a, vector3f const *b)
{
	real result = a->k * b->k;
	result += b->i * a->i;
	result += b->j * a->j;
	return result;
}

/* the triple product (a x b) . c: a and b turned about c, positive when b lies counterclockwise of a
   (collision_bsp_add_edge and biped_update_facing expand it) */
static inline real triple_product3f(vector3f const *a, vector3f const *b, vector3f const *c)
{
	vector3f cross;

	cross3f(a, b, &cross);
	return dot3f(&cross, c);
}

/* input scaled by a double factor, each component rounded back to real;
   input and output may be the same vector */
static inline vector3f *scale_vector_by_double(vector3f const *input, double scale, vector3f *output)
{
	output->i = scale * input->i;
	output->j = scale * input->j;
	output->k = scale * input->k;
	return output;
}

/* the vector expressed in the axes of a matrix: forward, left and up scaled
   by its components; vector and result may be the same */
static inline void vector3f_rotate_into_axes(matrix3x3 const *matrix, vector3f const *vector, vector3f *result)
{
	vector3f copy;

	if (vector == result)
	{
		copy = *vector;
		vector = &copy;
	}
	real i = vector->j * matrix->left.i;
	i += vector->k * matrix->up.i;
	i += vector->i * matrix->forward.i;
	result->i = i;
	real j = vector->i * matrix->forward.j;
	j += vector->j * matrix->left.j;
	j += vector->k * matrix->up.j;
	result->j = j;
	real k = vector->i * matrix->forward.k;
	k += vector->j * matrix->left.k;
	k += vector->k * matrix->up.k;
	result->k = k;
}

/* the sum a + b; result may be either input */
static __forceinline void vector3f_add(vector3f const *a, vector3f const *b, vector3f *result)
{
	result->i = a->i + b->i;
	result->j = a->j + b->j;
	result->k = a->k + b->k;
}

/* the point halfway between a and b */
static inline void point3f_midpoint(point3f const *a, point3f const *b, point3f *result)
{
	result->x = (a->x + b->x) * 0.5f;
	result->y = (a->y + b->y) * 0.5f;
	result->z = (a->z + b->z) * 0.5f;
}

/* a + b * scale, for a position or velocity moved along b; result may be either input */
static __forceinline void vector3f_add_scaled(vector3f const *a, vector3f const *b, real scale, vector3f *result)
{
	result->i = a->i + b->i * scale;
	result->j = a->j + b->j * scale;
	result->k = a->k + b->k * scale;
}


static __forceinline void scaled_difference3f(real const *first, real const *second, real scale, real *result)
{
    for (long component = 0; component < 3; ++component)
        result[component] = (second[component] - first[component]) * scale;
}

/* the rotation of an angle about a unit axis, from the angle's sine and cosine; each product of two
   components is stored in the matrix and then raised by the sine term there (camera_view_update_projection;
   camera_shake_randomize_transform writes the same rotation out) */
static inline void rotation_from_axis_sine_cosine(matrix3x3 *matrix, vector3f const *axis, real sine, real cosine)
{
	vector3f squares;
	squares.i = axis->i * axis->i;
	squares.j = axis->j * axis->j;
	squares.k = axis->k * axis->k;
	vector3f sine_axis;
	sine_axis.i = axis->i * sine;
	sine_axis.j = axis->j * sine;
	sine_axis.k = axis->k * sine;
	matrix->forward.i = (1.0f - squares.i) * cosine + squares.i;
	real t = 1.0f - cosine;
	matrix->forward.j = t * axis->i * axis->j;
	matrix->left.i = matrix->forward.j - sine_axis.k;
	matrix->forward.j += sine_axis.k;
	matrix->left.j = (1.0f - squares.j) * cosine + squares.j;
	matrix->forward.k = ((1.0f - cosine) * axis->k * axis->i);
	matrix->up.i = matrix->forward.k + sine_axis.j;
	matrix->forward.k -= sine_axis.j;
	matrix->up.k = (1.0f - squares.k) * cosine + squares.k;
	matrix->left.k = ((1.0f - cosine) * axis->k * axis->j);
	matrix->up.j = matrix->left.k - sine_axis.i;
	matrix->left.k += sine_axis.i;
}

/* result = point + vector * t (shared by actor_choose_dive_side and lens_flare_draw_test_quad) */
static inline void point_offset_along_vector(point3f const *point, vector3f const *vector, real t, point3f *result)
{
	result->x = vector->i * t + point->x;
	result->y = vector->j * t + point->y;
	result->z = vector->k * t + point->z;
}

/* the plane through the point with the given normal */
static inline void plane3f_from_normal_and_point(plane3f *plane, vector3f const *normal, point3f const *point)
{
	plane->n = *normal;
	plane->d = dot3f(&plane->n, (vector3f const *)point);
}

#endif
