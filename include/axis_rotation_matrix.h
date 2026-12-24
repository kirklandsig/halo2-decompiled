/* AXIS_ROTATION_MATRIX.H: the rotation matrix about a unit axis, as particle_on_model_draw and
   light_samples_update expand it */

#ifndef AXIS_ROTATION_MATRIX_H
#define AXIS_ROTATION_MATRIX_H

#include "real_math_types.h"
#include "normalize3d.h"

/* the rotation by an angle (given as its sine and cosine) about a unit axis, with the sine products
   taken through vector3f_scale and the i-j term as (j * t) * i (shared by particle_on_model_draw and
   light_samples_update; camera_view_update_projection expands rotation_from_axis_sine_cosine of
   vector_products.h instead) */
static inline void axis_rotation_from_sine_cosine(vector3f const *axis, real sine, real cosine, matrix3x3 *out)
{
	vector3f axis_squared, axis_sine;
	axis_squared.i=axis->i*axis->i;
	axis_squared.j=axis->j*axis->j;
	axis_squared.k=axis->k*axis->k;
	vector3f_scale(axis,sine,&axis_sine);
	out->forward.i=(1.0f-axis_squared.i)*cosine+axis_squared.i;
	real t=1.0f-cosine;
	out->forward.j=(axis->j*t)*axis->i;
	out->left.i=out->forward.j-axis_sine.k;
	out->forward.j+=axis_sine.k;
	out->left.j=(1.0f-axis_squared.j)*cosine+axis_squared.j;
	real tk=t*axis->k;
	out->forward.k=tk*axis->i;
	out->up.i=out->forward.k+axis_sine.j;
	out->forward.k-=axis_sine.j;
	out->up.k=(1.0f-axis_squared.k)*cosine+axis_squared.k;
	out->left.k=tk*axis->j;
	out->up.j=out->left.k-axis_sine.i;
	out->left.k+=axis_sine.i;
}

#endif
