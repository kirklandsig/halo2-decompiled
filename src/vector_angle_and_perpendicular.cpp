// @flags /O2 /Gr /arch:SSE
/* Angles between vectors, in radians, and vectors perpendicular to a given one. */

#include "base_definitions.h"
#include "globals.h"
#include "vector_magnitudes.h"
#include <math.h>
#include "vector_angle_and_perpendicular.h"

#define k_real_epsilon 0.0001f

// Returns the arc cosine; a value outside -1..1 is clamped first.
PRIVATE __forceinline real arccosine_pinned(real cosine);

// Returns the angle from one flat unit vector to another, negative when it turns clockwise.
// @retail 0x11cc90
real vector2f_signed_angle_between(
	vector2f const *from,
	vector2f const *to)
{
	real dot = from->i * to->i + from->j * to->j;
	real cosine = dot < -1.f ? -1.f : dot > 1.f ? 1.f : dot;
	real angle = arccosine_pinned(cosine);
	if (from->i * to->j - from->j * to->i < 0.f)
		angle = 0.f - angle;
	return angle;
}

PRIVATE __forceinline real arccosine_pinned(real cosine)
{
	return (real)acos(cosine < -1.f ? -1.f : cosine > 1.f ? 1.f : cosine);
}

// Returns the angle between two flat vectors of any length, or 0 when one has no length. It works from
// the cosine of twice the angle, which needs no square root. Squaring the dot product
// loses its sign, so a negative dot product selects the supplementary angle.
// @retail 0x11cd20
real vector2f_angle_between(
	vector2f const *first,
	vector2f const *second)
{
	real result = 0.f;
	real squared_length_product = (second->i * second->i + second->j * second->j) * (first->i * first->i + first->j * first->j);
	if (squared_length_product != 0.f)
	{
		real dot = second->i * first->i + second->j * first->j;
		real double_angle_cosine = dot / squared_length_product * dot * 2.f - 1.f;
		double_angle_cosine = double_angle_cosine < -1.f ? -1.f : double_angle_cosine > 1.f ? 1.f : double_angle_cosine;
		result = arccosine_pinned(double_angle_cosine) * 0.5f;
		if (dot < 0.f)
			result = g_vector_half_turn_radians - result;
	}
	return result;
}

// Returns the angle between two vectors of any length, or 0 when one has no length. It works like
// vector2f_angle_between.
// @retail 0x11ce20
real vector3f_angle_between(
	vector3f const *first,
	vector3f const *second)
{
	real result = 0.f;
	real squared_length_product = (second->i * second->i + second->j * second->j + second->k * second->k) *
		(first->i * first->i + first->j * first->j + first->k * first->k);
	if (squared_length_product != 0.f)
	{
		real dot = second->k * first->k + second->j * first->j + second->i * first->i;
		real double_angle_cosine = dot / squared_length_product * dot * 2.f - 1.f;
		double_angle_cosine = double_angle_cosine < -1.f ? -1.f : double_angle_cosine > 1.f ? 1.f : double_angle_cosine;
		result = arccosine_pinned(double_angle_cosine) * 0.5f;
		if (dot < 0.f)
			result = g_vector_half_turn_radians - result;
	}
	return result;
}

// Returns the angle between two unit vectors, and exactly 0 when their bits match.
// @retail 0x11cf50
real unit_vector3f_angle_between(vector3f const *first, vector3f const *second)
{
	real angle;
	if (((long const *)first)[0] == ((long const *)second)[0] &&
		((long const *)first)[1] == ((long const *)second)[1] &&
		((long const *)first)[2] == ((long const *)second)[2])
		angle = 0.f;
	else
	{
		real dot = first->k * second->k + first->j * second->j + first->i * second->i;
		real cosine = dot < -1.f ? -1.f : dot > 1.f ? 1.f : dot;
		angle = arccosine_pinned(cosine);
	}
	return angle;
}

// Gives some vector perpendicular to the one given, not normalized. The component with the smallest
// absolute value becomes 0 and the other two change places, one with its sign turned, so the result is not
// zero unless vector is. The output must be separate from the input.
// @retail 0x11d000
vector3f *vector3f_get_any_perpendicular(
	vector3f const *vector,
	vector3f *out)
{
	real abs_i = (real)fabs(vector->i);
	real abs_j = (real)fabs(vector->j);
	real abs_k = (real)fabs(vector->k);
	if (abs_j >= abs_i && abs_k >= abs_i)
	{
		out->i = 0.f;
		out->j = vector->k;
		out->k = 0.f - vector->j;
	}
	else if (abs_k >= abs_j)
	{
		out->i = 0.f - vector->k;
		out->j = 0.f;
		out->k = vector->i;
	}
	else
	{
		out->i = vector->j;
		out->j = 0.f - vector->i;
		out->k = 0.f;
	}
	return out;
}

// Writes the perpendicular closest to world up into out and returns out. The forward vector must have unit length.
// If its horizontal component has length below 0.0001, uses world forward crossed with the input instead.
// @retail 0x11d090
vector3f *vector3f_get_up_for_forward(
	vector3f const *forward,
	vector3f *out)
{
	vector3f right;
	real length;
	right.i = forward->j;
	right.j = 0.f - forward->i;
	right.k = 0.f;
	length = (real)sqrt(right.j * right.j + right.i * right.i + right.k * right.k);
	if (!(k_real_epsilon > fabs(length)))
	{
		real inverse_length = 1.f / length;
		right.i = inverse_length * right.i;
		right.j = inverse_length * right.j;
		right.k = inverse_length * right.k;
	}
	else
		length = 0.f;
	if (length == 0.f)
		right = *g_real_math_forward3d;
	real up_k = right.i * forward->j - forward->i * right.j;
	real up_j = forward->i * right.k - forward->k * right.i;
	real up_i = forward->k * right.j - right.k * forward->j;
	out->i = up_i;
	out->j = up_j;
	out->k = up_k;
	return out;
}
