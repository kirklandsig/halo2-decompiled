// @flags /O2 /Ob1 /Gr /arch:SSE
/* Sets of three axes, the limiting and splitting of vectors, and rotations represented by quaternions
   (a three-component vector and a scalar). */

#include "base_definitions.h"
#include "globals.h"
#include "vector_magnitudes.h"
#include <math.h>
#include "vector_products.h"
#include "vector_basis_and_quaternion.h"
#include "vector_angle_and_perpendicular.h"

#define k_real_epsilon 0.0001f
#define k_minimum_rotation_scale 0.001f /* below this quaternion_from_two_directions makes a half turn */

extern real const g_real_math_two_pi, g_math_real_pi;

// A full turn in radians. The original sets it at start-up from g_real_math_two_pi.
real g_vector_full_turn_radians = g_real_math_two_pi;
// Half a turn in radians. The original sets it at start-up from g_math_real_pi.
real g_vector_half_turn_radians = g_math_real_pi;
// The world down axis (0, 0, -1), which is the up axis of g_matrix4x3_negative_identity.
// The pointer has a writable type, but the matrix is constant. This file uses the axis only for comparison.
vector3f *g_real_math_down3d = (vector3f *)&g_matrix4x3_negative_identity.up;

// Builds perpendicular unit axes and writes the corrected up axis to up_out. Forward defaults to world
// forward if shorter than 0.0001. If the cross product is too short, retries with world up,
// or with world forward when each forward component is within 0.0001 of world up or down.
// @retail 0x11d180
void axes_from_forward_and_up(
	vector3f const *forward_in,
	vector3f const *up_in,
	vector3f *forward_out,
	vector3f *left_out,
	vector3f *up_out)
{
	*forward_out = *forward_in;
	if (vector3f_normalize_get_length(forward_out) == 0.f)
		*forward_out = *g_real_math_forward3d;
	cross3f_staged(up_in, forward_out, left_out);
	if (vector3f_normalize_get_length(left_out) == 0.f)
	{
		vector3f fallback_axis;
		if ((fabs(forward_out->i - g_real_math_up3d->i) < k_real_epsilon &&
			fabs(forward_out->j - g_real_math_up3d->j) < k_real_epsilon &&
			fabs(forward_out->k - g_real_math_up3d->k) < k_real_epsilon)
			|| (fabs(forward_out->i - g_real_math_down3d->i) < k_real_epsilon &&
			fabs(forward_out->j - g_real_math_down3d->j) < k_real_epsilon &&
			fabs(forward_out->k - g_real_math_down3d->k) < k_real_epsilon))
			fallback_axis = *g_real_math_forward3d;
		else
			fallback_axis = *g_real_math_up3d;
		cross3f_staged(&fallback_axis, forward_out, left_out);
		vector3f_normalize_get_length(left_out);
	}
	cross3f_staged(forward_out, left_out, up_out);
	vector3f_normalize_get_length(up_out);
}

// Limits a direction to a cone about cone_axis and returns true if the direction lies outside the cone.
// Copies a direction inside the cone or on its edge to out and returns false.
// For an outside direction, writes the nearest direction on the edge to out unless the cross product
// is shorter than 0.0001. In that case an arbitrary perpendicular to cone_axis supplies the rotation axis.
// Both inputs are unit vectors. The sine and cosine describe the cone half-angle.
// @retail 0x11d3b0
bool vector3f_limit_to_cone(
	vector3f const *vector,
	vector3f *out,
	vector3f const *cone_axis,
	real sine,
	real cosine)
{
	vector3f rotation_axis;
	if (cosine <= vector->j * cone_axis->j + vector->i * cone_axis->i + cone_axis->k * vector->k)
	{
		*out = *vector;
		return false;
	}
	rotation_axis.i = vector->k * cone_axis->j - vector->j * cone_axis->k;
	rotation_axis.j = vector->i * cone_axis->k - cone_axis->i * vector->k;
	rotation_axis.k = vector->j * cone_axis->i - vector->i * cone_axis->j;
	if (vector3f_normalize_get_length(&rotation_axis) == 0.f)
	{
		vector3f_get_any_perpendicular(cone_axis, &rotation_axis);
		vector3f_normalize_get_length(&rotation_axis);
	}

	// Rotate the cone axis toward the input by the half-angle. The cross product below
	// takes the cone axis first, hence the minus sign on the sine term.
	*out = *cone_axis;
	{
		real axis_scale = (out->k * rotation_axis.k + out->j * rotation_axis.j + out->i * rotation_axis.i) * (1.f - cosine);
		real cross_i = out->j * rotation_axis.k - out->k * rotation_axis.j;
		real cross_j = out->k * rotation_axis.i - out->i * rotation_axis.k;
		real cross_k = out->i * rotation_axis.j - out->j * rotation_axis.i;
		out->i = out->i * cosine + axis_scale * rotation_axis.i - cross_i * sine;
		out->j = out->j * cosine + axis_scale * rotation_axis.j - cross_j * sine;
		out->k = out->k * cosine + axis_scale * rotation_axis.k - cross_k * sine;
	}
	return true;
}

// Splits vector into its part along the unit direction (projection) and the rest (rejection). Either
// output may be null. To get the rejection, keep projection separate from vector.
// @retail 0x11d580
void vector3f_split_along_direction(
	vector3f const *vector,
	vector3f const *direction,
	vector3f *projection,
	vector3f *rejection)
{
	vector3f local_projection;
	real dot = vector->j * direction->j + direction->k * vector->k + vector->i * direction->i;
	if (!projection)
		projection = &local_projection;
	projection->i = direction->i * dot;
	projection->j = dot * direction->j;
	projection->k = direction->k * dot;
	if (rejection)
	{
		rejection->i = vector->i - projection->i;
		rejection->j = vector->j - projection->j;
		rejection->k = vector->k - projection->k;
	}
}

// Scales a quaternion to length 1, or makes it the identity when it is zero.
// @retail 0x11d610
void quaternion_make_unit(quaternionf *quaternion)
{
	real length_squared = quaternion->i * quaternion->i + quaternion->j * quaternion->j +
		quaternion->k * quaternion->k + quaternion->w * quaternion->w;
	if (length_squared > 0.f)
	{
		real inverse_length = 1.f / (real)sqrt(length_squared);
		quaternion->i = quaternion->i * inverse_length;
		quaternion->j = quaternion->j * inverse_length;
		quaternion->k = quaternion->k * inverse_length;
		quaternion->w = quaternion->w * inverse_length;
	}
	else
	{
		quaternion->i = 0.f;
		quaternion->j = 0.f;
		quaternion->k = 0.f;
		quaternion->w = 1.f;
	}
}

// Builds the quaternion that turns unit vector from into unit vector to. If sqrt(2 * (1 + dot3f(from, to)))
// is below k_minimum_rotation_scale, the result represents a half turn about an unnormalized perpendicular to from.
// @retail 0x11d6a0
void quaternion_from_two_directions(
	quaternionf *out,
	vector3f const *from,
	vector3f const *to)
{
	real scale = (dot3f(from, to) + 1.f) * 2.f;
	real w;
	if (!(scale > 0.f))
		scale = 0.f;
	scale = (real)sqrt(scale);
	if (scale >= k_minimum_rotation_scale)
	{
		real inverse_scale;
		cross3f_staged(from, to, &out->vector);
		inverse_scale = 1.f / scale;
		out->i *= inverse_scale;
		out->j *= inverse_scale;
		out->k *= inverse_scale;
		w = scale * 0.5f;
	}
	else
	{
		vector3f_get_any_perpendicular(from, &out->vector);
		w = 0.f;
	}
	out->w = w;
}

// Turns a quaternion into an axis and an angle of at most half a turn, in radians. For a larger angle it
// gives the shorter turn about the opposite axis. A vector part shorter than 0.0001 stays unscaled
// and counts as zero when computing the angle.
// @retail 0x11d790
void quaternion_get_angle_and_axis(
	quaternionf const *quaternion,
	real *angle,
	vector3f *axis)
{
	real w;
	real vector_length;
	real radians;
	*axis = quaternion->vector;
	w = quaternion->w;
	vector_length = vector3f_normalize_get_length(axis);
	radians = (real)atan2(vector_length, w) * 2.f;
	*angle = radians;
	if (radians > g_vector_half_turn_radians)
	{
		axis->i = 0.f - axis->i;
		axis->j = 0.f - axis->j;
		axis->k = 0.f - axis->k;
		*angle = g_vector_full_turn_radians - *angle;
	}
}

// Multiplies two quaternions (left times right); out may be either of them.
// @retail 0x11d820
void quaternion_product(
	quaternionf const *left,
	quaternionf const *right,
	quaternionf *out)
{
	quaternionf copy;
	if (left == out)
	{
		copy = *left;
		left = &copy;
	}
	if (right == out)
	{
		copy = *right;
		right = &copy;
	}
	out->i = right->w * left->i + right->k * left->j + left->w * right->i - right->j * left->k;
	out->j = left->k * right->i + right->w * left->j + left->w * right->j - left->i * right->k;
	out->k = right->w * left->k + right->j * left->i + left->w * right->k - right->i * left->j;
	out->w = right->w * left->w - left->i * right->i - right->j * left->j - left->k * right->k;
}
