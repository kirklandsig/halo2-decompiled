/* The types that quaternion_and_segment_math.cpp works on: a transform made with a quaternion, and a box. */

#ifndef QUATERNION_AND_SEGMENT_MATH_H
#define QUATERNION_AND_SEGMENT_MATH_H

#include "base_definitions.h"
#include "real_math_types.h"

/* A point is scaled and rotated first and then moved by the position. */
struct real_quaternion_transform
{
	quaternionf rotation;
	point3f position;
	real scale;
};

/* A box along the axes, with its lower and upper bound on each. */
struct box3f
{
	real x0, x1;
	real y0, y1;
	real z0, z1;
};

union vector2f;

/* Returns the short letter code of a language, or an empty string for English and for any other number. */
char const *__fastcall language_get_code(long language);

/* Caches the console's game region on the first call. North America is 0, Japan is 1, the rest of the
   world is 2 and manufacturing is 3. An unknown region counts as 0. */
long __fastcall console_get_region();

/* Mixes two quaternions linearly along the shorter way and normalizes the result. The rotation goes from b
   at t = 0 to a at t = 1. A negative dot product makes the second endpoint the normalized negation of
   a. */
void __fastcall quaternion_blend_linear(quaternionf const *b, quaternionf const *a, quaternionf *out, real t);

/* Blends from a toward b without normalizing. */
void __fastcall quaternion_blend_spherical(
	quaternionf const *a, quaternionf const *b, quaternionf *out, real t);

/* Rotates a point by a unit quaternion. */
void __fastcall quaternion_rotate_point(quaternionf const *q, point3f const *v, point3f *out);

/* Combines two transforms: the result does what b does and then what a does. out may be a or b. */
void __fastcall quaternion_transform_multiply(
	real_quaternion_transform const *a, real_quaternion_transform *out,
	real_quaternion_transform const *b);

/* Inverts a transform. A scale of 0, which has no inverse, becomes 10000. */
void __fastcall quaternion_transform_invert(
	real_quaternion_transform const *in, real_quaternion_transform *out);

/* Computes the yaw (i) and pitch (j) of a direction, in radians. */
vector2f *__fastcall vector3f_get_yaw_and_pitch(vector2f *angles, vector3f const *v);

/* Returns the squared distance from a point to a line segment. b is the point, a the start of the segment
   and d the vector to its end. A segment of length 0.01 or less counts as its start point. */
real __fastcall point_to_segment_distance_squared(point3f const *b, point3f const *a, vector3f const *d);

/* Tells whether two line segments come within a radius of each other. a and b are the starts, u and v the
   vectors to the ends. */
long __fastcall segments_are_within_radius(
	point3f const *a, vector3f const *u, point3f const *b, vector3f const *v, real radius);

/* Returns where a ray enters a sphere, as a multiple of direction: 0 when it starts inside, and the
   largest real when it misses the sphere, only touches it or points away from it. */
real __fastcall ray_get_sphere_entry(
	point3f const *origin, vector3f const *direction, point3f const *center, real radius);

/* Tells whether a point lies on the triangle a, b, c, within 0.01 of its plane, and gives the weights of b
   (u) and c (v) for the point projected along the dominant axis of the normal. Only a hit sets u and v. */
bool __fastcall point_is_on_triangle(
	point3f const *p, point3f const *a, point3f const *b, point3f const *c, real *u, real *v);

/* Lists the eight corners of a box and returns 8. The x bound changes fastest, then y, then z. The array
   must hold eight points, because maximum_vertex_count is not looked at. */
long __fastcall box3f_get_corners(box3f const *rectangle, long maximum_vertex_count, point3f vertices[]);

/* Returns squared distance for segments starting at a and b with displacements u and v. */
real __fastcall segment_to_segment_distance_squared(
	point3f const *a, vector3f const *u, point3f const *b, vector3f const *v);

#endif
