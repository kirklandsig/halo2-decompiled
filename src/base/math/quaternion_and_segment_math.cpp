// @flags /O2 /Gr /arch:SSE
/* Blends rotations, combines and inverts transforms, measures how far a point or a line segment is
   from a segment, tests segments and rays against spheres and tells whether a point lies on a triangle.
   It also lists the corners of a box and converts a direction to yaw and pitch.
   A unit quaternion represents a rotation with four numbers. Opposite signs on all four numbers give
   the same rotation. A transform scales a point, rotates it and then moves it.
   Start with quaternion_blend_linear for rotations and point_to_segment_distance_squared
   for distances. The distance between two segments is computed at the end of the file
   in segment_to_segment_distance_squared. */

#include "base_definitions.h"
#include "segment_sphere.h"
#include "globals.h"
#include "quaternion_and_segment_math.h"
#include "vector_magnitudes.h"
#include "vector_products.h"
#include "vector2f_products.h"
#include <float.h>
#include <math.h>
#include <xtl.h>
#include "language.h"
#include "vector_basis_and_quaternion.h"
#include "vector_dominant_axis.h"

/* The tolerance of this file's tests on sines, squared lengths and doubled areas. As a squared length
   it stands for a length of 0.01. */
#define k_real_epsilon 0.0001f

/* What quaternion_transform_invert gives as the inverse of a scale of 0. */
#define k_zero_scale_inverse 10000.f

/* Flattens a point by dropping its coordinate along axis. side is true if the surface's normal points in the
   positive direction of that axis. It decides the order of the other two coordinates, so that corners that run
   counterclockwise around the normal stay counterclockwise when flattened. Defined in decal_placement.cpp. */
inline void decal_flatten_point(real const *point, short axis, bool side, point2f *out);

// Blends linearly from first at fraction = 0 to second at 1 and normalizes the result.
// A negative dot product selects -second for the shorter arc.
// If the squared length of the blend is 0, the result is the identity rotation.
// @retail 0x11d950
void quaternion_blend_linear(
	quaternionf const *first,
	quaternionf const *second,
	quaternionf *out,
	real fraction)
{
	real first_weight = 1.f - fraction;
	real dot = second->k * first->k + second->j * first->j + first->w * second->w + first->i * second->i;

	if (dot < 0.f)
		fraction = 0.f - fraction;
	out->i = first->i * first_weight + second->i * fraction;
	out->j = second->j * fraction + first_weight * first->j;
	out->k = second->k * fraction + first_weight * first->k;
	out->w = first->w * first_weight + fraction * second->w;
	quaternion_make_unit(out);
}

/* The working values of quaternion_blend_spherical, in one struct to match the original's code.
   The angle's storage is reused for the rounded fraction when the sine is near zero. */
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

// Blends from first toward second without normalizing the result. Each weight is the sine of a part of the
// angle between the two, divided by the sine of the whole angle. A negative dot product keeps the longer
// angle but negates second's weight, giving -second at fraction = 1.
// If the whole angle's sine has a magnitude below 0.0001, the function rounds the fraction and clamps it
// to 0 or 1. It selects first or second without a sign change.
// @retail 0x11da10
void quaternion_blend_spherical(
	quaternionf const *first,
	quaternionf const *second,
	quaternionf *out,
	real fraction)
{
	s_quaternion_arc_terms arc_terms;
	arc_terms.first_weight = 1.f - fraction;
	arc_terms.angle_cosine = first->j * second->j + first->k * second->k + second->i * first->i + first->w * second->w;
	real angle_sine;
	real second_weight;

	if (arc_terms.angle_cosine > 1.f)
		arc_terms.angle_cosine = 1.f;
	else if (-1.f > arc_terms.angle_cosine)
		arc_terms.angle_cosine = -1.f;
	arc_terms.angle = (real)acos(arc_terms.angle_cosine);
	angle_sine = (real)sin(arc_terms.angle);
	if (!(k_real_epsilon > (real)fabs(angle_sine)))
	{
		real inverse_sine = 1.f / angle_sine;

		second_weight = (real)sin(arc_terms.angle * fraction) * inverse_sine;
		arc_terms.first_weight = (real)sin(arc_terms.angle * arc_terms.first_weight) * inverse_sine;
		if (arc_terms.angle_cosine < 0.f)
			second_weight = 0.f - second_weight;
	}
	else
	{
		// The repeated rounding matches the original's code.
		__asm
		{
			fld fraction
			fistp arc_terms.rounded_fraction
		}
		if (0.f > (real)arc_terms.rounded_fraction)
		{
			second_weight = 0.f;
		}
		else
		{
			__asm
			{
				fld fraction
				fistp arc_terms.rounded_fraction
			}
			if ((real)arc_terms.rounded_fraction > 1.f)
			{
				second_weight = 1.f;
			}
			else
			{
				__asm
				{
					fld fraction
					fistp arc_terms.rounded_fraction
				}
				second_weight = (real)arc_terms.rounded_fraction;
			}
		}
		arc_terms.first_weight = 1.f - second_weight;
	}
	out->i = first->i * arc_terms.first_weight + second->i * second_weight;
	out->j = second->j * second_weight + arc_terms.first_weight * first->j;
	out->k = second->k * second_weight + arc_terms.first_weight * first->k;
	out->w = second->w * second_weight + first->w * arc_terms.first_weight;
}

/* Multiplies each coordinate of point by scale, writes the scaled point to result and returns result.
   point and result may be the same point. */
static __inline point3f *point3f_scale(point3f const *point, real scale, point3f *result)
{
	result->x = scale * point->x;
	result->y = scale * point->y;
	result->z = scale * point->z;
	return result;
}

// Rotates a point by a unit quaternion.
__inline void quaternion_rotate_point(
	quaternionf const *rotation,
	point3f const *point,
	point3f *out)
{
	real w_squared = rotation->w * rotation->w;
	real point_scale = w_squared * 2.f - 1.f;
	real dot = rotation->i * point->x + rotation->j * point->y + rotation->k * point->z;
	real double_dot = dot * 2.f;
	real double_w = rotation->w * 2.f;
	real cross_x = rotation->j * point->z - point->y * rotation->k;
	real cross_y = point->x * rotation->k - rotation->i * point->z;
	real cross_z = rotation->i * point->y - rotation->j * point->x;

	out->x = cross_x * double_w + point->x * point_scale + rotation->i * double_dot;
	out->y = rotation->j * double_dot + cross_y * double_w + point_scale * point->y;
	out->z = point->z * point_scale + cross_z * double_w + double_dot * rotation->k;
}

// Combines two transforms: the result applies inner and then outer. out may be outer or inner.
// @retail 0x11dbb0
void quaternion_transform_multiply(
	real_quaternion_transform const *outer,
	real_quaternion_transform *out,
	real_quaternion_transform const *inner)
{
	real_quaternion_transform copy;

	if (outer == out)
	{
		copy = *outer;
		outer = &copy;
	}
	if (inner == out)
	{
		copy = *inner;
		inner = &copy;
	}
	quaternion_product(&outer->rotation, &inner->rotation, &out->rotation);
	quaternion_rotate_point(&outer->rotation, &inner->position, &out->position);
	if (outer->scale != 1.f)
	{
		point3f_scale(&out->position, outer->scale, &out->position);
		out->scale = inner->scale * outer->scale;
	}
	else
	{
		out->scale = inner->scale;
	}
	out->position.x = outer->position.x + out->position.x;
	out->position.y = outer->position.y + out->position.y;
	out->position.z = outer->position.z + out->position.z;
}

// Inverts a transform. A scale of 0, which has no inverse, becomes 10000.
// @retail 0x11dd80
void quaternion_transform_invert(
	real_quaternion_transform const *in,
	real_quaternion_transform *out)
{
	real inverse_scale;

	// Negating w gives the same rotation as negating i, j and k, which is the inverse.
	out->rotation = in->rotation;
	out->rotation.w = out->rotation.w * -1.f;
	quaternion_rotate_point(&out->rotation, &in->position, &out->position);
	if (0.f == in->scale)
		inverse_scale = k_zero_scale_inverse;
	else if (1.f == in->scale)
		inverse_scale = 1.f;
	else
		inverse_scale = 1.f / in->scale;
	point3f_scale(&out->position, inverse_scale, &out->position);
	out->scale = inverse_scale;
	out->position.x = out->position.x * -1.f;
	out->position.y = out->position.y * -1.f;
	out->position.z = out->position.z * -1.f;
}

// Computes the yaw (i) and pitch (j) of a direction in radians and returns angles.
// @retail 0x11df30
vector2f *vector3f_get_yaw_and_pitch(
	vector2f *angles,
	vector3f const *direction)
{
	angles->i = (real)atan2(direction->j, direction->i);
	angles->j = (real)atan2(direction->k, sqrt(direction->j * direction->j + direction->i * direction->i));
	return angles;
}

// Returns the squared distance from point to a line segment starting at segment_start with the given displacement.
// A segment of length 0.01 or less counts as its start point.
// @retail 0x11e000
real point_to_segment_distance_squared(
	point3f const *point,
	point3f const *segment_start,
	vector3f const *displacement)
{
	real result;

	if (length_sq3f(displacement) > k_real_epsilon)
	{
		vector3f start_to_point;
		vector3d_from_points3d(segment_start, point, &start_to_point);
		real fraction = dot3f(&start_to_point, displacement) / length_sq3f(displacement);
		vector3f offset;
		vector3f_add_scaled(&start_to_point, displacement,
			-(fraction < 0.f ? 0.f : (fraction > 1.f ? 1.f : fraction)), &offset);
		result = length_sq3f(&offset);
	}
	else
	{
		vector3f to_start;
		vector3d_from_points3d(point, segment_start, &to_start);
		result = length_sq3f(&to_start);
	}
	return result;
}

/* Returns the dot product. dot3f_reversed below adds the three products in the opposite order, which can change
   the last digits. Each function uses the order of the original's code. */
PRIVATE inline real segment_sphere_dot_product(vector3f const *first, vector3f const *second)
{
	return first->i * second->i + first->j * second->j + first->k * second->k;
}

// Tells whether a line segment starts inside a sphere or enters it. displacement is the vector from the segment's
// start to its end. The segment's line crosses the sphere's surface at the fractions t that solve
// segment_length_squared * t * t + 2 * b * t + c = 0. The function tests whether the smaller t is below 1
// without computing it. c is positive for a start outside the sphere. b is negative if the segment starts by
// coming closer to the sphere's center.
// @retail 0x11e5e0
bool segment_intersects_sphere(
	point3f const *segment_start,
	vector3f const *displacement,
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
		vector3f segment = *displacement;
		real b = segment_sphere_dot_product(&delta, &segment);

		if (b >= 0.f)
			return false;
		else
		{
			real segment_length_squared = segment_sphere_dot_product(&segment, &segment);
			// Without the usual factor 4, since b is half of the equation's middle term
			real discriminant = b * b - segment_length_squared * c;

			if (discriminant <= 0.f)
				return false;
			else
			{
				// The segment enters before its end if sqrt(discriminant) > end_term. Comparing the squares
				// saves the square root.
				real end_term = 0.f - segment_length_squared - b;

				if (end_term < 0.f)
					return true;
				return discriminant > end_term * end_term;
			}
		}
	}
}

/* Returns the dot product, adding the products from k to i. */
PRIVATE __forceinline real dot3f_reversed(vector3f const *first, vector3f const *second)
{
	return first->k * second->k + first->j * second->j + first->i * second->i;
}

/* Clamps a fraction of a segment to the range [0, 1]. Fractions in that range stay unchanged. */
PRIVATE __forceinline real segment_fraction_clamp(real fraction)
{
	return fraction < 0.0f ? 0.0f : (fraction > 1.0f ? 1.0f : fraction);
}

/* Writes the cross product of the two vectors to out. */
PRIVATE __forceinline void cross3f_to_output(vector3f const *first, vector3f const *second, vector3f *out)
{
	out->i = first->j * second->k - second->j * first->k;
	out->j = first->k * second->i - first->i * second->k;
	out->k = second->j * first->i - first->j * second->i;
}

/* Writes the point origin + direction * fraction. Fractions 0 and 1 give the two ends of a segment. */
PRIVATE __forceinline void segment_get_point_at(point3f const *origin, vector3f const *direction, real fraction, point3f *out)
{
	out->x = direction->i * fraction + origin->x;
	out->y = direction->j * fraction + origin->y;
	out->z = direction->k * fraction + origin->z;
}

/* Estimates the closest points on nearly parallel segments and on some short segments at any angle.
   Both callers use this estimate when the squared length of the cross product is below 0.0001.
   Each point is written as a fraction of the way from its segment's start to its end. The function projects
   both ends of the other segment onto this one, clamps the two fractions to [0, 1] and averages them.
   A segment of length 0.01 or less uses its start. The estimate can overstate the distance.
   delta runs from the first segment's start to the second's. */
PRIVATE __forceinline void parallel_segments_get_fractions(
	vector3f const *first_vector, vector3f const *second_vector, vector3f const *delta,
	real *first_fraction, real *second_fraction)
{
	real vector_dot = dot3f_reversed(first_vector, second_vector);
	real first_length_squared = first_vector->j * first_vector->j + first_vector->k * first_vector->k + first_vector->i * first_vector->i;
	if (first_length_squared > k_real_epsilon)
	{
		real inverse = 1.0f / first_length_squared;
		real start = dot3f_reversed(first_vector, delta) * inverse;
		real end = vector_dot * inverse + start;
		*first_fraction = (segment_fraction_clamp(start) + segment_fraction_clamp(end)) * 0.5f;
	}
	else
		*first_fraction = 0.0f;
	real second_length_squared = second_vector->j * second_vector->j + second_vector->k * second_vector->k + second_vector->i * second_vector->i;
	if (second_length_squared > k_real_epsilon)
	{
		real inverse = 1.0f / second_length_squared;
		real start = 0.0f - dot3f_reversed(second_vector, delta) * inverse;
		real end = vector_dot * inverse + start;
		*second_fraction = (segment_fraction_clamp(start) + segment_fraction_clamp(end)) * 0.5f;
	}
	else
		*second_fraction = 0.0f;
}

// Returns 1 if two segments come within radius of each other, otherwise 0. first_vector and second_vector run
// from first_start and second_start to the respective ends. If a closest point on either infinite line lies
// beyond an end, the function centers a sphere of the given radius on that end. A sphere test passes if the
// other segment starts inside or enters before its own end. If both ends need testing, either test can pass.
// In all other cases a distance of exactly radius counts.
// If the squared length of the vectors' cross product is below 0.0001, the function uses the estimate
// of parallel_segments_get_fractions, which can miss a hit.
// @retail 0x11ea30
long segments_are_within_radius(
	point3f const *first_start, vector3f const *first_vector,
	point3f const *second_start, vector3f const *second_vector, real radius)
{
	vector3f delta;
	vector3d_from_points3d(first_start, second_start, &delta);
	vector3f normal;
	cross3f_to_output(first_vector, second_vector, &normal);
	real normal_squared = dot3f_reversed(&normal, &normal);
	real first_fraction, second_fraction;
	if (!(fabs(normal_squared) < k_real_epsilon))
	{
		// The fractions locate the closest points on the infinite lines.
		real inverse = 1.0f / normal_squared;
		normal.i *= inverse;
		normal.j *= inverse;
		normal.k *= inverse;
		vector3f first_cross;
		cross3f_to_output(&delta, second_vector, &first_cross);
		first_fraction = dot3f_reversed(&first_cross, &normal);
		vector3f second_cross;
		cross3f_to_output(&delta, first_vector, &second_cross);
		second_fraction = dot3f_reversed(&second_cross, &normal);
		// Each fraction outside the segment selects an endpoint to test.
		bool first_outside = first_fraction < 0.0f || first_fraction > 1.0f;
		bool second_outside = second_fraction < 0.0f || second_fraction > 1.0f;
		if (first_outside || second_outside)
		{
			point3f first_endpoint, second_endpoint;
			if (first_outside)
				segment_get_point_at(first_start, first_vector, first_fraction < 0.0f ? 0.0f : 1.0f, &first_endpoint);
			if (second_outside)
				segment_get_point_at(second_start, second_vector, second_fraction < 0.0f ? 0.0f : 1.0f, &second_endpoint);
			if ((first_outside && segment_intersects_sphere(second_start, second_vector, &first_endpoint, radius)) ||
				(second_outside && segment_intersects_sphere(first_start, first_vector, &second_endpoint, radius)))
				return 1;
			return 0;
		}
	}
	else
		parallel_segments_get_fractions(first_vector, second_vector, &delta, &first_fraction, &second_fraction);
	point3f first_point;
	segment_get_point_at(first_start, first_vector, first_fraction, &first_point);
	point3f second_point;
	segment_get_point_at(second_start, second_vector, second_fraction, &second_point);
	vector3f difference;
	vector3d_from_points3d(&first_point, &second_point, &difference);
	if (dot3f_reversed(&difference, &difference) <= radius * radius)
		return 1;
	return 0;
}

// Returns the sphere entry point as a multiple of direction, or FLT_MAX for a miss or tangency.
// A ray pointing away from the sphere also gives FLT_MAX if it starts on or outside the surface.
// Returns 0 if the ray starts inside or points inward from the surface. b and c have the same meaning
// as in segment_intersects_sphere.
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
		vector3f ray_direction = *direction;
		real b = ray_direction.i * delta.i + ray_direction.j * delta.j + ray_direction.k * delta.k;

		if (b >= 0.f)
			return FLT_MAX;
		else
		{
			real direction_length_squared = ray_direction.k * ray_direction.k + ray_direction.j * ray_direction.j + ray_direction.i * ray_direction.i;
			real discriminant = b * b - direction_length_squared * c;

			if (discriminant <= 0.f)
				return FLT_MAX;
			return (0.f - b - (real)sqrt(discriminant)) / direction_length_squared;
		}
	}
}

// Returns true if point is less than 0.01 from the triangle's plane and its projection passes the area
// and edge tests. The projection drops the coordinate where the normal has its largest absolute component.
// Twice the projected triangle's area must exceed 0.0001. A point just outside an edge can pass.
// Outside an edge, twice the area between the edge and the projected point must be
// below 0.0001 at AB and AC or at most 0.0001 at BC.
// Only a hit sets weight_b and weight_c. In the projection the point is
// vertex_a + weight_b * (vertex_b - vertex_a) + weight_c * (vertex_c - vertex_a).
// @retail 0x11e800
bool point_is_on_triangle(
	point3f const *point, point3f const *vertex_a, point3f const *vertex_b, point3f const *vertex_c,
	real *weight_b, real *weight_c)
{
	vector3f normal, to_point, edge_ab, edge_ac;
	real plane_dot;

	vector3d_from_points3d(vertex_a, point, &to_point);
	vector3d_from_points3d(vertex_a, vertex_b, &edge_ab);
	vector3d_from_points3d(vertex_a, vertex_c, &edge_ac);
	cross3f_to_output(&edge_ab, &edge_ac, &normal);
	plane_dot = dot3f(&normal, &to_point);
	if (plane_dot * plane_dot < length_sq3f(&normal) * k_real_epsilon)
	{
		short axis = vector3f_get_dominant_axis(&normal);
		bool positive = normal.n[axis] > 0.f;
		vector2f to_point_2d, edge_ab_2d;
		decal_flatten_point(edge_ab.n, axis, positive, &edge_ab_2d.xy);
		decal_flatten_point(to_point.n, axis, positive, &to_point_2d.xy);
		real double_area_c = cross_product2d(&edge_ab_2d, &to_point_2d);

		if (double_area_c > -k_real_epsilon)
		{
			vector2f edge_ac_2d;
			decal_flatten_point(edge_ac.n, axis, positive, &edge_ac_2d.xy);
			real double_area_b = cross_product2d(&to_point_2d, &edge_ac_2d);

			if (double_area_b > -k_real_epsilon)
			{
				real double_area = cross_product2d(&edge_ab_2d, &edge_ac_2d);

				if (-k_real_epsilon > double_area || double_area > k_real_epsilon)
				{
					if (double_area_b + double_area_c <= double_area + k_real_epsilon)
					{
						real inverse_double_area = 1.f / double_area;

						*weight_b = inverse_double_area * double_area_b;
						*weight_c = inverse_double_area * double_area_c;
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
	box3f const *box,
	long maximum_vertex_count,
	point3f vertices[])
{
	vertices[0].x = box->x0;
	vertices[0].y = box->y0;
	vertices[0].z = box->z0;
	vertices[1].x = box->x1;
	vertices[1].y = box->y0;
	vertices[1].z = box->z0;
	vertices[2].x = box->x0;
	vertices[2].y = box->y1;
	vertices[2].z = box->z0;
	vertices[3].x = box->x1;
	vertices[3].y = box->y1;
	vertices[3].z = box->z0;
	vertices[4].x = box->x0;
	vertices[4].y = box->y0;
	vertices[4].z = box->z1;
	vertices[5].x = box->x1;
	vertices[5].y = box->y0;
	vertices[5].z = box->z1;
	vertices[6].x = box->x0;
	vertices[6].y = box->y1;
	vertices[6].z = box->z1;
	vertices[7].x = box->x1;
	vertices[7].y = box->y1;
	vertices[7].z = box->z1;
	return k_box3f_corner_count;
}

/* Writes the cross product of the two vectors to out. This helper and the next do the same as cross3f_to_output and
   segment_get_point_at. The copies are there to match the original's code. */
PRIVATE __forceinline void segment_distance_cross_product(vector3f const *first, vector3f const *second, vector3f *out)
{
	out->i = first->j * second->k - second->j * first->k;
	out->j = first->k * second->i - first->i * second->k;
	out->k = second->j * first->i - first->j * second->i;
}

/* Writes the point origin + direction * fraction. Fractions 0 and 1 give the two ends of a segment. */
PRIVATE __forceinline void segment_distance_point_at(point3f const *origin, vector3f const *direction, real fraction, point3f *out)
{
	out->x = direction->i * fraction + origin->x;
	out->y = direction->j * fraction + origin->y;
	out->z = direction->k * fraction + origin->z;
}

// Returns the squared distance between two segments. first_vector and second_vector run from first_start
// and second_start to the respective ends. If a closest point on either line lies beyond an end, the function
// tests that end against the other segment. It takes the lesser distance when both ends need testing.
// Each endpoint test treats the other segment as its start if its length is 0.01 or less.
// Nearly parallel segments and some short segments use averaged projections instead.
// See parallel_segments_get_fractions. The averaged projections and the use of a short segment's start
// can both overestimate the distance.
// @retail 0x11e130
real segment_to_segment_distance_squared(
	point3f const *first_start, vector3f const *first_vector,
	point3f const *second_start, vector3f const *second_vector)
{
	vector3f delta;
	vector3d_from_points3d(first_start, second_start, &delta);
	vector3f normal;
	segment_distance_cross_product(first_vector, second_vector, &normal);
	real normal_squared = dot3f_reversed(&normal, &normal);
	real first_fraction, second_fraction;
	if (!(fabs(normal_squared) < k_real_epsilon))
	{
		// The fractions locate the closest points on the infinite lines.
		real inverse = 1.0f / normal_squared;
		normal.i *= inverse;
		normal.j *= inverse;
		normal.k *= inverse;
		vector3f first_cross;
		segment_distance_cross_product(&delta, second_vector, &first_cross);
		first_fraction = dot3f_reversed(&first_cross, &normal);
		vector3f second_cross;
		segment_distance_cross_product(&delta, first_vector, &second_cross);
		second_fraction = dot3f_reversed(&second_cross, &normal);
		// Each fraction outside the segment selects an endpoint to test.
		bool first_outside = first_fraction < 0.0f || first_fraction > 1.0f;
		bool second_outside = second_fraction < 0.0f || second_fraction > 1.0f;
		if (first_outside || second_outside)
		{
			real first_distance_squared = FLT_MAX;
			real second_distance_squared = FLT_MAX;
			if (first_outside)
			{
				point3f endpoint;
				segment_distance_point_at(first_start, first_vector, first_fraction < 0.0f ? 0.0f : 1.0f, &endpoint);
				first_distance_squared = point_to_segment_distance_squared(&endpoint, second_start, second_vector);
			}
			if (second_outside)
			{
				point3f endpoint;
				segment_distance_point_at(second_start, second_vector, second_fraction < 0.0f ? 0.0f : 1.0f, &endpoint);
				second_distance_squared = point_to_segment_distance_squared(&endpoint, first_start, first_vector);
			}
			return first_distance_squared > second_distance_squared ?
				second_distance_squared : first_distance_squared;
		}
	}
	else
		parallel_segments_get_fractions(first_vector, second_vector, &delta, &first_fraction, &second_fraction);
	point3f first_point;
	segment_distance_point_at(first_start, first_vector, first_fraction, &first_point);
	point3f second_point;
	segment_distance_point_at(second_start, second_vector, second_fraction, &second_point);
	vector3f difference;
	vector3d_from_points3d(&first_point, &second_point, &difference);
	return dot3f_reversed(&difference, &difference);
}
