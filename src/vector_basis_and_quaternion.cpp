// @flags /O2 /Ob1 /Gr /arch:SSE
/* Sets of three axes, the limiting and splitting of vectors, and the basic operations on quaternions. */

#include "base_definitions.h"
#include "globals.h"
#include "vector_magnitudes.h"
#include <math.h>
#include "vector_products.h"

extern real const g_real_math_two_pi, g_math_real_pi;

// A full turn in radians. The original sets it at start-up from g_real_math_two_pi.
real g_vector_full_turn_radians = g_real_math_two_pi;
// Half a turn in radians. The original sets it at start-up from g_math_real_pi.
real g_vector_half_turn_radians = g_math_real_pi;
vector3f *g_real_math_down3d = (vector3f *)&g_matrix4x3_negative_identity.up;

real vector3f_normalize_get_length(vector3f *v);
vector3f *vector3f_get_any_perpendicular(vector3f const *v, vector3f *out);

// Builds perpendicular unit axes and writes the corrected up axis to out. Forward defaults to world
// forward if shorter than 0.0001. If the cross product is too short, retries with world up,
// or with world forward when each forward component is within 0.0001 of world up or down.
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

// Returns true if a lies outside the cone about b and moves it to the nearest edge in out. Both inputs
// are unit vectors. The sine and cosine describe the cone half-angle. If the cross product is shorter
// than 0.0001, an arbitrary perpendicular to b supplies the rotation axis instead.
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

// Splits the vector a into its part along the unit direction b (projection) and the rest (rejection). Either
// output may be null. To get the rejection, keep the projection separate from a.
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

// Builds the quaternion that turns unit vector a into unit vector b. If sqrt(2 * (1 + dot3f(a, b))) is
// below 0.001, the result represents a half turn about an unnormalized perpendicular to a.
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

// Turns a quaternion into an axis and an angle of at most half a turn, in radians. For a larger angle it
// gives the shorter turn about the opposite axis. A vector part shorter than 0.0001 stays unscaled
// and counts as zero when computing the angle.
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

// Multiplies two quaternions (a times b); out may be either of them.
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
