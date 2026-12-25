// @flags /O2 /Gr /arch:SSE
/* Math on quaternions (blending, and transforms made with them), on line segments, spheres, triangles and
   boxes. The file also holds the letter codes of the languages and the region of the console. */

#include "base_definitions.h"
#include "segment_sphere.h"
#include "globals.h"
#include "quaternion_and_segment_math.h"
#include "vector_magnitudes.h"
#include "vector_products.h"
#include "vector2f_products.h"
#include <math.h>
#include <xtl.h>
#include "vector_basis_and_quaternion.h"
#include "vector_dominant_axis.h"

inline void decal_flatten_point(real const *point, short axis, bool side, point2f *out);

/* The cached region is NONE until the first query. */
long g_console_cached_region = -1;

// Returns the short letter code of a language (1 to 8), or an empty string for any other number.
// @retail 0x11cb00
char const *language_get_code(
	long language)
{
	struct
	{
		long language;
		char const *name;
	} const names[9] =
	{
		{ 0, "" },
		{ 1, "jpn" },
		{ 2, "de" },
		{ 3, "fr" },
		{ 4, "sp" },
		{ 5, "it" },
		{ 6, "kor" },
		{ 7, "cht" },
		{ 8, "pt" }
	};
	char const *name = "";
	dword i = 0;

	do
	{
		if (names[i].language == language)
		{
			name = names[i].name;
			break;
		}
		i++;
	}
	while (i < 9);
	return name;
}

// Caches the console's game region on the first call. North America is 0, Japan is 1, the rest of the
// world is 2 and manufacturing is 3. An unknown region counts as 0.
// @retail 0x11cbb0
long console_get_region()
{
	if (g_console_cached_region == NONE)
	{
		long region = 0;

		switch (XGetGameRegion())
		{
		case XC_GAME_REGION_NA:
			region = 0;
			break;
		case XC_GAME_REGION_JAPAN:
			region = 1;
			break;
		case XC_GAME_REGION_RESTOFWORLD:
			region = 2;
			break;
		case XC_GAME_REGION_MANUFACTURING:
			region = 3;
			break;
		}
		g_console_cached_region = region;
	}
	return g_console_cached_region;
}

// Mixes two quaternions linearly along the shorter way and normalizes the result. The rotation goes from b
// at t = 0 to a at t = 1. A negative dot product makes the second endpoint the normalized negation of a.
// @retail 0x11d950
void quaternion_blend_linear(
	quaternionf const *b,
	quaternionf const *a,
	quaternionf *out,
	real t)
{
	real s = 1.f - t;
	real dot = a->k * b->k + a->j * b->j + b->w * a->w + b->i * a->i;

	if (dot < 0.f)
		t = 0.f - t;
	out->i = b->i * s + a->i * t;
	out->j = a->j * t + s * b->j;
	out->k = a->k * t + s * b->k;
	out->w = b->w * s + t * a->w;
	quaternion_make_unit(out);
}

/* The working values of quaternion_blend_spherical, in one struct to match the original's code. */
struct s_quaternion_arc_terms
{
	real angle_cosine;
	real first_weight;
	union
	{
		real angle;
		long rounded_fraction;
	};
};

// Blends from a toward b without normalizing. A negative dot product negates b's weight but keeps
// the longer angle, so t = 1 yields -b. If the angle's sine has magnitude below 0.0001, the function
// instead rounds t and clamps it to 0 or 1 to select a or b without changing signs.
// @retail 0x11da10
void quaternion_blend_spherical(
	quaternionf const *a,
	quaternionf const *b,
	quaternionf *out,
	real t)
{
	s_quaternion_arc_terms arc_terms;
	arc_terms.first_weight = 1.f - t;
	arc_terms.angle_cosine = a->j * b->j + a->k * b->k + b->i * a->i + a->w * b->w;
	real sin_omega;
	real ta;

	if (arc_terms.angle_cosine > 1.f)
		arc_terms.angle_cosine = 1.f;
	else if (-1.f > arc_terms.angle_cosine)
		arc_terms.angle_cosine = -1.f;
	arc_terms.angle = (real)acos(arc_terms.angle_cosine);
	sin_omega = (real)sin(arc_terms.angle);
	if (!(0.0001f > (real)fabs(sin_omega)))
	{
		real inv = 1.f / sin_omega;

		ta = (real)sin(arc_terms.angle * t) * inv;
		arc_terms.first_weight = (real)sin(arc_terms.angle * arc_terms.first_weight) * inv;
		if (arc_terms.angle_cosine < 0.f)
			ta = 0.f - ta;
	}
	else
	{
		// The repeated rounding matches the original's code.
		__asm
		{
			fld t
			fistp arc_terms.rounded_fraction
		}
		if (0.f > (real)arc_terms.rounded_fraction)
		{
			ta = 0.f;
		}
		else
		{
			__asm
			{
				fld t
				fistp arc_terms.rounded_fraction
			}
			if ((real)arc_terms.rounded_fraction > 1.f)
			{
				ta = 1.f;
			}
			else
			{
				__asm
				{
					fld t
					fistp arc_terms.rounded_fraction
				}
				ta = (real)arc_terms.rounded_fraction;
			}
		}
		arc_terms.first_weight = 1.f - ta;
	}
	out->i = a->i * arc_terms.first_weight + b->i * ta;
	out->j = b->j * ta + arc_terms.first_weight * a->j;
	out->k = b->k * ta + arc_terms.first_weight * a->k;
	out->w = b->w * ta + a->w * arc_terms.first_weight;
}

/* p and result may be the same point. */
static __inline point3f *point3f_scale(point3f const *p, real s, point3f *result)
{
	result->x = s * p->x;
	result->y = s * p->y;
	result->z = s * p->z;
	return result;
}

// Rotates a point by a unit quaternion.
__inline void quaternion_rotate_point(
	quaternionf const *q,
	point3f const *v,
	point3f *out)
{
	real square = q->w * q->w;
	real m = square * 2.f - 1.f;
	real dot = q->i * v->x + q->j * v->y + q->k * v->z;
	real d = dot * 2.f;
	real w2 = q->w * 2.f;
	real cx = q->j * v->z - v->y * q->k;
	real cy = v->x * q->k - q->i * v->z;
	real cz = q->i * v->y - q->j * v->x;

	out->x = cx * w2 + v->x * m + q->i * d;
	out->y = q->j * d + cy * w2 + m * v->y;
	out->z = v->z * m + cz * w2 + d * q->k;
}

// Combines two transforms: the result does what b does and then what a does. out may be a or b.
// @retail 0x11dbb0
void quaternion_transform_multiply(
	real_quaternion_transform const *a,
	real_quaternion_transform *out,
	real_quaternion_transform const *b)
{
	real_quaternion_transform temp;

	if (a == out)
	{
		temp = *a;
		a = &temp;
	}
	if (b == out)
	{
		temp = *b;
		b = &temp;
	}
	quaternion_product(&a->rotation, &b->rotation, &out->rotation);
	quaternion_rotate_point(&a->rotation, &b->position, &out->position);
	if (a->scale != 1.f)
	{
		point3f_scale(&out->position, a->scale, &out->position);
		out->scale = b->scale * a->scale;
	}
	else
	{
		out->scale = b->scale;
	}
	out->position.x = a->position.x + out->position.x;
	out->position.y = a->position.y + out->position.y;
	out->position.z = a->position.z + out->position.z;
}

// Inverts a transform. A scale of 0, which has no inverse, becomes 10000.
// @retail 0x11dd80
void quaternion_transform_invert(
	real_quaternion_transform const *in,
	real_quaternion_transform *out)
{
	real inv;

	out->rotation = in->rotation;
	out->rotation.w = out->rotation.w * -1.f;
	quaternion_rotate_point(&out->rotation, &in->position, &out->position);
	if (0.f == in->scale)
		inv = 10000.f;
	else if (1.f == in->scale)
		inv = 1.f;
	else
		inv = 1.f / in->scale;
	point3f_scale(&out->position, inv, &out->position);
	out->scale = inv;
	out->position.x = out->position.x * -1.f;
	out->position.y = out->position.y * -1.f;
	out->position.z = out->position.z * -1.f;
}

// Computes the yaw (i) and pitch (j) of a direction, in radians.
// @retail 0x11df30
vector2f *vector3f_get_yaw_and_pitch(
	vector2f *angles,
	vector3f const *v)
{
	angles->i = (real)atan2(v->j, v->i);
	angles->j = (real)atan2(v->k, sqrt(v->j * v->j + v->i * v->i));
	return angles;
}

// Returns the squared distance from a point to a line segment. b is the point, a the start of the segment and
// d the vector to its end. A segment of length 0.01 or less counts as its start point.
// @retail 0x11e000
real point_to_segment_distance_squared(
	point3f const *b,
	point3f const *a,
	vector3f const *d)
{
	real result;

#if GAME_BUILD // The console adds the products in these orders, and the last digits of a sum depend on its order.
	real length_squared = d->j * d->j + d->k * d->k + d->i * d->i;
	if (length_squared > 0.0001f)
#else
	if (length_sq3f(d) > 0.0001f)
#endif
	{
		vector3f v;
		vector3d_from_points3d(a, b, &v);
#if GAME_BUILD
		real t = (v.i * d->i + v.k * d->k + v.j * d->j) / length_squared;
#else
		real t = dot3f(&v, d) / length_sq3f(d);
#endif
		vector3f diff;
		vector3f_add_scaled(&v, d, -(t < 0.f ? 0.f : (t > 1.f ? 1.f : t)), &diff);
		result = length_sq3f(&diff);
	}
	else
	{
		vector3f u;
		vector3d_from_points3d(b, a, &u);
		result = length_sq3f(&u);
	}
	return result;
}

PRIVATE inline real segment_sphere_dot_product(vector3f const *a, vector3f const *b)
{
	return a->i * b->i + a->j * b->j + a->k * b->k;
}

// Tells whether a line segment starts inside a sphere or enters it. direction is the vector to the segment's
// end.
// @retail 0x11e5e0
bool segment_intersects_sphere(
	point3f const *segment_start,
	vector3f const *direction,
	point3f const *sphere_origin,
	real radius)
{
	vector3f delta;
	real c;

	delta.i = segment_start->x - sphere_origin->x;
	delta.j = segment_start->y - sphere_origin->y;
	delta.k = segment_start->z - sphere_origin->z;
	c = segment_sphere_dot_product(&delta, &delta) - radius * radius;

	if (c < 0.f)
		return true;
	else
	{
		vector3f d = *direction;
		real b = segment_sphere_dot_product(&delta, &d);

		if (b >= 0.f)
			return false;
		else
		{
			real a = segment_sphere_dot_product(&d, &d);
			real disc = b * b - a * c;

			if (disc <= 0.f)
				return false;
			else
			{
				real e = 0.f - a - b;

				if (e < 0.f)
					return true;
				return disc > e * e;
			}
		}
	}
}

PRIVATE __forceinline vector3f cross3f_by_value(vector3f const *a, vector3f const *b)
{
	vector3f result;
	result.i = a->j * b->k - b->j * a->k;
	result.j = a->k * b->i - a->i * b->k;
	result.k = b->j * a->i - a->j * b->i;
	return result;
}

PRIVATE __forceinline real dot3f_reversed(vector3f const *a, vector3f const *b)
{
	return a->k * b->k + a->j * b->j + a->i * b->i;
}

PRIVATE __forceinline real segment_parameter_clamp(real value)
{
	return value < 0.0f ? 0.0f : (value > 1.0f ? 1.0f : value);
}

PRIVATE __forceinline point3f segment_get_point_by_value(point3f const *origin, vector3f const *direction, real parameter)
{
	point3f result;
	result.x = direction->i * parameter + origin->x;
	result.y = direction->j * parameter + origin->y;
	result.z = direction->k * parameter + origin->z;
	return result;
}

PRIVATE __forceinline void cross3f_to_output(vector3f const *a, vector3f const *b, vector3f *out)
{
	out->i = a->j * b->k - b->j * a->k;
	out->j = a->k * b->i - a->i * b->k;
	out->k = b->j * a->i - a->j * b->i;
}

PRIVATE __forceinline void segment_get_point_at(point3f const *origin, vector3f const *direction, real parameter, point3f *out)
{
	out->x = direction->i * parameter + origin->x;
	out->y = direction->j * parameter + origin->y;
	out->z = direction->k * parameter + origin->z;
}

/* For nearly parallel segments, project each segment's endpoints onto the other, clamp each fraction
   to [0, 1] and average the two fractions. A segment of length 0.01 or less uses its start instead.
   The resulting pair of points can be farther apart than the minimum distance. */
PRIVATE __forceinline void parallel_segments_get_parameters(vector3f const *u, vector3f const *v, vector3f const *delta, real *ta, real *tb)
{
	real uv = dot3f_reversed(u, v);
	real uu = u->j * u->j + u->k * u->k + u->i * u->i;
	if (uu > 0.0001f)
	{
		real inverse = 1.0f / uu;
		real start = dot3f_reversed(u, delta) * inverse;
		real end = uv * inverse + start;
		*ta = (segment_parameter_clamp(start) + segment_parameter_clamp(end)) * 0.5f;
	}
	else
		*ta = 0.0f;
	real vv = v->j * v->j + v->k * v->k + v->i * v->i;
	if (vv > 0.0001f)
	{
		real inverse = 1.0f / vv;
		real start = 0.0f - dot3f_reversed(v, delta) * inverse;
		real end = uv * inverse + start;
		*tb = (segment_parameter_clamp(start) + segment_parameter_clamp(end)) * 0.5f;
	}
	else
		*tb = 0.0f;
}

// Tells whether two line segments come within a radius of each other. a and b are the starts, u and v the
// vectors to the ends. Exactly one radius counts except in the endpoint sphere tests, which require
// entry into the sphere. Nearly parallel segments use parallel_segments_get_parameters.
// @retail 0x11ea30
long segments_are_within_radius(point3f const *a, vector3f const *u, point3f const *b, vector3f const *v, real radius)
{
	vector3f delta;
	vector3d_from_points3d(a, b, &delta);
	vector3f normal;
	cross3f_to_output(u, v, &normal);
	real normal_squared = dot3f_reversed(&normal, &normal);
	real ta, tb;
	if (!(fabs(normal_squared) < 0.0001f))
	{
		real inverse = 1.0f / normal_squared;
		normal.i *= inverse;
		normal.j *= inverse;
		normal.k *= inverse;
		vector3f cross_a;
		cross3f_to_output(&delta, v, &cross_a);
		ta = dot3f_reversed(&cross_a, &normal);
		vector3f cross_b;
		cross3f_to_output(&delta, u, &cross_b);
		tb = dot3f_reversed(&cross_b, &normal);
		bool outside_a = ta < 0.0f || ta > 1.0f;
		bool outside_b = tb < 0.0f || tb > 1.0f;
		if (outside_a || outside_b)
		{
			point3f endpoint_a, endpoint_b;
			if (outside_a)
				segment_get_point_at(a, u, ta < 0.0f ? 0.0f : 1.0f, &endpoint_a);
			if (outside_b)
				segment_get_point_at(b, v, tb < 0.0f ? 0.0f : 1.0f, &endpoint_b);
			if ((outside_a && segment_intersects_sphere(b, v, &endpoint_a, radius)) ||
				(outside_b && segment_intersects_sphere(a, u, &endpoint_b, radius)))
				return 1;
			return 0;
		}
	}
	else
		parallel_segments_get_parameters(u, v, &delta, &ta, &tb);
	point3f point_a;
	segment_get_point_at(a, u, ta, &point_a);
	point3f point_b;
	segment_get_point_at(b, v, tb, &point_b);
	vector3f difference;
	vector3d_from_points3d(&point_a, &point_b, &difference);
	if (dot3f_reversed(&difference, &difference) <= radius * radius)
		return 1;
	return 0;
}

// Returns where a ray enters a sphere, as a multiple of direction: 0 when it starts inside, and the largest
// real when it misses the sphere, only touches it or points away from it.
// @retail 0x11e6f0
real ray_get_sphere_entry(
	point3f const *origin,
	vector3f const *direction,
	point3f const *center,
	real radius)
{
	vector3f delta;
	real c;

	delta.i = origin->x - center->x;
	delta.j = origin->y - center->y;
	delta.k = origin->z - center->z;
	c = delta.k * delta.k + delta.j * delta.j + delta.i * delta.i - radius * radius;

	if (c < 0.f)
		return 0.f;
	else
	{
		vector3f d = *direction;
		real b = d.i * delta.i + d.j * delta.j + d.k * delta.k;

		if (b >= 0.f)
			return 3.4028235e38f;
		else
		{
			real a = d.k * d.k + d.j * d.j + d.i * d.i;
			real disc = b * b - a * c;

			if (disc <= 0.f)
				return 3.4028235e38f;
			return (0.f - b - (real)sqrt(disc)) / a;
		}
	}
}

// Tells whether a point lies on the triangle a, b, c, within 0.01 of its plane, and gives the weights of b
// (u) and c (v) for the point projected along the dominant axis of the normal. Only a hit sets u and v.
// @retail 0x11e800
bool point_is_on_triangle(point3f const *p, point3f const *a, point3f const *b, point3f const *c, real *u, real *v)
{
	vector3f n, w, e2, e1;
	real d;

	vector3d_from_points3d(a, p, &w);
	vector3d_from_points3d(a, b, &e2);
	vector3d_from_points3d(a, c, &e1);
	cross3f_to_output(&e2, &e1, &n);
	d = dot3f(&n, &w);
	if (d * d < length_sq3f(&n) * 0.0001f)
	{
		short axis = vector3f_get_dominant_axis(&n);
		bool positive = n.n[axis] > 0.f;
		vector2f w2, b2;
		decal_flatten_point(e2.n, axis, positive, (point2f *)&b2);
		decal_flatten_point(w.n, axis, positive, (point2f *)&w2);
		real ca = cross_product2d(&b2, &w2);

		if (ca > -0.0001f)
		{
			vector2f c2;
			decal_flatten_point(e1.n, axis, positive, (point2f *)&c2);
			real cb = cross_product2d(&w2, &c2);

			if (cb > -0.0001f)
			{
				real cd = cross_product2d(&b2, &c2);

				if (-0.0001f > cd || cd > 0.0001f)
				{
					if (cb + ca <= cd + 0.0001f)
					{
						real inv = 1.f / cd;

						*u = inv * cb;
						*v = inv * ca;
						return true;
					}
				}
			}
		}
	}
	return false;
}

// Lists the eight corners of a box and returns 8. The x bound changes fastest, then y, then z. The array must
// hold eight points, because maximum_vertex_count is not looked at.
// @retail 0x11f9a0
long box3f_get_corners(
	box3f const *rectangle,
	long maximum_vertex_count,
	point3f vertices[])
{
	vertices[0].x = rectangle->x0;
	vertices[0].y = rectangle->y0;
	vertices[0].z = rectangle->z0;
	vertices[1].x = rectangle->x1;
	vertices[1].y = rectangle->y0;
	vertices[1].z = rectangle->z0;
	vertices[2].x = rectangle->x0;
	vertices[2].y = rectangle->y1;
	vertices[2].z = rectangle->z0;
	vertices[3].x = rectangle->x1;
	vertices[3].y = rectangle->y1;
	vertices[3].z = rectangle->z0;
	vertices[4].x = rectangle->x0;
	vertices[4].y = rectangle->y0;
	vertices[4].z = rectangle->z1;
	vertices[5].x = rectangle->x1;
	vertices[5].y = rectangle->y0;
	vertices[5].z = rectangle->z1;
	vertices[6].x = rectangle->x0;
	vertices[6].y = rectangle->y1;
	vertices[6].z = rectangle->z1;
	vertices[7].x = rectangle->x1;
	vertices[7].y = rectangle->y1;
	vertices[7].z = rectangle->z1;
	return 8;
}

/* This and segment_distance_point_at do the same as cross3f_to_output and segment_get_point_at. They exist
   twice to match the original's code. */
PRIVATE __forceinline void segment_distance_cross_product(vector3f const *a, vector3f const *b, vector3f *out)
{
	out->i = a->j * b->k - b->j * a->k;
	out->j = a->k * b->i - a->i * b->k;
	out->k = b->j * a->i - a->j * b->i;
}

PRIVATE __forceinline void segment_distance_point_at(point3f const *origin, vector3f const *direction, real parameter, point3f *out)
{
	out->x = direction->i * parameter + origin->x;
	out->y = direction->j * parameter + origin->y;
	out->z = direction->k * parameter + origin->z;
}

// Returns squared distance for segments starting at a and b with displacements u and v. If a closest
// point on either line lies beyond an end, tests that end against the other segment and takes the lesser
// distance when both need testing. Nearly parallel segments use averaged projections that can overestimate.
// @retail 0x11e130
real segment_to_segment_distance_squared(point3f const *a, vector3f const *u, point3f const *b, vector3f const *v)
{
	vector3f delta;
	vector3d_from_points3d(a, b, &delta);
	vector3f normal;
	segment_distance_cross_product(u, v, &normal);
	real normal_squared = dot3f_reversed(&normal, &normal);
	real ta, tb;
	if (!(fabs(normal_squared) < 0.0001f))
	{
		real inverse = 1.0f / normal_squared;
		normal.i *= inverse;
		normal.j *= inverse;
		normal.k *= inverse;
		vector3f cross_a;
		segment_distance_cross_product(&delta, v, &cross_a);
		ta = dot3f_reversed(&cross_a, &normal);
		vector3f cross_b;
		segment_distance_cross_product(&delta, u, &cross_b);
		tb = dot3f_reversed(&cross_b, &normal);
		bool outside_a = ta < 0.0f || ta > 1.0f;
		bool outside_b = tb < 0.0f || tb > 1.0f;
		if (outside_a || outside_b)
		{
			real distance_a = 3.402823466e+38f;
			real distance_b = 3.402823466e+38f;
			if (outside_a)
			{
				point3f endpoint;
				segment_distance_point_at(a, u, ta < 0.0f ? 0.0f : 1.0f, &endpoint);
				distance_a = point_to_segment_distance_squared(&endpoint, b, v);
			}
			if (outside_b)
			{
				point3f endpoint;
				segment_distance_point_at(b, v, tb < 0.0f ? 0.0f : 1.0f, &endpoint);
				distance_b = point_to_segment_distance_squared(&endpoint, a, u);
			}
			return distance_a > distance_b ? distance_b : distance_a;
		}
	}
	else
		parallel_segments_get_parameters(u, v, &delta, &ta, &tb);
	point3f point_a;
	segment_distance_point_at(a, u, ta, &point_a);
	point3f point_b;
	segment_distance_point_at(b, v, tb, &point_b);
	vector3f difference;
	vector3d_from_points3d(&point_a, &point_b, &difference);
	return dot3f_reversed(&difference, &difference);
}
