#ifndef AXIS_ROTATION_H
#define AXIS_ROTATION_H

/* a vector turned about a unit axis, as the game's callers inline it: vector3d_rotate_about_axis
   (actor_behavior_flee_projectile_start, cloth_get_wind) and vector3f_rotate_about_axis (axes_rotate_by_vector,
   camera_effects_request_kick, actor_flight_turn_toward, object_lighting_build_record) */

#include "real_math_types.h"

/* turns a vector about a unit axis by the angle whose sine and cosine are
   given */
static inline void vector3d_rotate_about_axis(vector3f *vector, vector3f const *axis, real sine, real cosine)
{
	real vector_k = vector->k;
	real projection = (vector->i * axis->i + vector->j * axis->j + vector_k * axis->k) * (1.f - cosine);
	real cross_i = vector->j * axis->k - vector_k * axis->j;
	real cross_j = vector_k * axis->i - vector->i * axis->k;
	real cross_k = vector->i * axis->j - vector->j * axis->i;
	vector->i = vector->i * cosine + projection * axis->i - cross_i * sine;
	vector->j = vector->j * cosine + projection * axis->j - cross_j * sine;
	vector->k = vector_k * cosine + projection * axis->k - cross_k * sine;
}

/* turns v about a unit axis by the angle whose sine and cosine are given;
   the same rotation as vector3d_rotate_about_axis without the named k (axes_rotate_by_vector
   expands it twice, item_update_motion four times) */
static inline void vector3f_rotate_about_axis(vector3f *v, vector3f const *axis, real sine, real cosine)
{
	real projection = (axis->i * v->i + axis->j * v->j + axis->k * v->k) * (1.f - cosine);
	real cross_i = v->j * axis->k - v->k * axis->j;
	real cross_j = v->k * axis->i - v->i * axis->k;
	real cross_k = v->i * axis->j - v->j * axis->i;
	v->i = v->i * cosine + projection * axis->i - cross_i * sine;
	v->j = v->j * cosine + projection * axis->j - cross_j * sine;
	v->k = v->k * cosine + projection * axis->k - cross_k * sine;
}

#endif
