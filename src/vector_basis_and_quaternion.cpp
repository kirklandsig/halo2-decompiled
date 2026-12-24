// @flags /O2 /Ob1 /Gr /arch:SSE
/* VECTOR_BASIS_AND_QUATERNION.CPP: vector and quaternion math */

#include "base_definitions.h"
#include "globals.h"
#include "vector_magnitudes.h"
#include <math.h>
#include "vector_products.h"

extern real const g_real_math_two_pi, g_math_real_pi;

// retail sets this at start-up (0x376f54) from the constant at 0x43f17c
real g_vector_full_turn_radians = g_real_math_two_pi;
// retail sets this at start-up (0x376f74) from the constant at 0x45dddc
real g_vector_half_turn_radians = g_math_real_pi;
vector3f *g_real_math_down3d = (vector3f *)&g_matrix4x3_negative_identity.up;

real vector3f_normalize_get_length(vector3f *v);
vector3f *vector3f_get_any_perpendicular(vector3f const *v, vector3f *out);

// Builds three perpendicular unit axes from a forward vector and a rough up vector.
// @retail 0x11d180
void axes_from_forward_and_up(
	vector3f const *in,
	vector3f const *up,
	vector3f *forward,
	vector3f *left,
	vector3f *out)
{
	*forward = *in;
	if (vector3f_normalize_get_length(forward) == 0.f)
		*forward = *g_real_math_forward3d;
	cross3f_staged(up, forward, left);
	if (vector3f_normalize_get_length(left) == 0.f)
	{
		vector3f axis;
		if ((fabs(forward->i - g_real_math_up3d->i) < 0.0001f && fabs(forward->j - g_real_math_up3d->j) < 0.0001f && fabs(forward->k - g_real_math_up3d->k) < 0.0001f)
			|| (fabs(forward->i - g_real_math_down3d->i) < 0.0001f && fabs(forward->j - g_real_math_down3d->j) < 0.0001f && fabs(forward->k - g_real_math_down3d->k) < 0.0001f))
			axis = *g_real_math_forward3d;
		else
			axis = *g_real_math_up3d;
		cross3f_staged(&axis, forward, left);
		vector3f_normalize_get_length(left);
	}
	cross3f_staged(forward, left, out);
	vector3f_normalize_get_length(out);
}

// Turns a direction back to the edge of a cone around another if it lies outside; true if it did.
// @retail 0x11d3b0
bool vector3f_limit_to_cone(
	vector3f const *a,
	vector3f *out,
	vector3f const *b,
	real sine,
	real cosine)
{
	vector3f axis;
	if (cosine <= a->j * b->j + a->i * b->i + b->k * a->k)
	{
		*out = *a;
		return false;
	}
	axis.i = a->k * b->j - a->j * b->k;
	axis.j = a->i * b->k - b->i * a->k;
	axis.k = a->j * b->i - a->i * b->j;
	if (vector3f_normalize_get_length(&axis) == 0.f)
	{
		vector3f_get_any_perpendicular(b, &axis);
		vector3f_normalize_get_length(&axis);
	}
	*out = *b;
	{
		real d = (out->k * axis.k + out->j * axis.j + out->i * axis.i) * (1.f - cosine);
		real t0 = out->j * axis.k - out->k * axis.j;
		real t1 = out->k * axis.i - out->i * axis.k;
		real t2 = out->i * axis.j - out->j * axis.i;
		out->i = out->i * cosine + d * axis.i - t0 * sine;
		out->j = out->j * cosine + d * axis.j - t1 * sine;
		out->k = out->k * cosine + d * axis.k - t2 * sine;
	}
	return true;
}

// Splits a vector into its part along a unit direction and the rest.
// @retail 0x11d580
void vector3f_split_along_direction(
	vector3f const *a,
	vector3f const *b,
	vector3f *projection,
	vector3f *rejection)
{
	vector3f local;
	real d = a->j * b->j + b->k * a->k + a->i * b->i;
	if (!projection)
		projection = &local;
	projection->i = b->i * d;
	projection->j = d * b->j;
	projection->k = b->k * d;
	if (rejection)
	{
		rejection->i = a->i - projection->i;
		rejection->j = a->j - projection->j;
		rejection->k = a->k - projection->k;
	}
}

// Scales a quaternion to length 1, or makes it the identity when it is zero.
// @retail 0x11d610
void quaternion_make_unit(quaternionf *q)
{
	real sum = q->i * q->i + q->j * q->j + q->k * q->k + q->w * q->w;
	if (sum > 0.f)
	{
		real inv = 1.f / (real)sqrt(sum);
		q->i = q->i * inv;
		q->j = q->j * inv;
		q->k = q->k * inv;
		q->w = q->w * inv;
	}
	else
	{
		q->i = 0.f;
		q->j = 0.f;
		q->k = 0.f;
		q->w = 1.f;
	}
}

// Builds the quaternion that turns one unit vector into another.
// @retail 0x11d6a0
void quaternion_from_two_directions(
	quaternionf *out,
	vector3f const *a,
	vector3f const *b)
{
	real s = (dot3f(a, b) + 1.f) * 2.f;
	real w;
	if (!(s > 0.f))
		s = 0.f;
	s = (real)sqrt(s);
	if (s >= 0.001f)
	{
		real inv;
		cross3f_staged(a, b, (vector3f *)out);
		inv = 1.f / s;
		out->i *= inv;
		out->j *= inv;
		out->k *= inv;
		w = s * 0.5f;
	}
	else
	{
		vector3f_get_any_perpendicular(a, (vector3f *)out);
		w = 0.f;
	}
	out->w = w;
}

// Turns a quaternion into an axis and an angle of at most half a turn.
// @retail 0x11d790
void quaternion_get_angle_and_axis(
	quaternionf const *q,
	real *angle,
	vector3f *axis)
{
	real w;
	real m;
	real a;
	*axis = *(vector3f const *)q;
	w = q->w;
	m = vector3f_normalize_get_length(axis);
	a = (real)atan2(m, w) * 2.f;
	*angle = a;
	if (a > g_vector_half_turn_radians)
	{
		axis->i = 0.f - axis->i;
		axis->j = 0.f - axis->j;
		axis->k = 0.f - axis->k;
		*angle = g_vector_full_turn_radians - *angle;
	}
}

// Multiplies two quaternions; the result may be either of them.
// @retail 0x11d820
void quaternion_product(
	quaternionf const *a,
	quaternionf const *b,
	quaternionf *out)
{
	quaternionf t;
	if (a == out)
	{
		t = *a;
		a = &t;
	}
	if (b == out)
	{
		t = *b;
		b = &t;
	}
	out->i = b->w * a->i + b->k * a->j + a->w * b->i - b->j * a->k;
	out->j = a->k * b->i + b->w * a->j + a->w * b->j - a->i * b->k;
	out->k = b->w * a->k + b->j * a->i + a->w * b->k - b->i * a->j;
	out->w = b->w * a->w - a->i * b->i - b->j * a->j - a->k * b->k;
}
