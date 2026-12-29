/* Blends rotations, combines and inverts transforms, and finds yaw, pitch and distances between points and segments.
   Also tests a ray against a sphere and a point against a triangle, and lists the corners of a box. */

#ifndef QUATERNION_AND_SEGMENT_MATH_H
#define QUATERNION_AND_SEGMENT_MATH_H

#include "base_definitions.h"
#include "real_math_types.h"

/* A point is scaled and rotated first and then moved by the position.
   Animation layers use this view of rigid_transform_scaled from scratch_pose.h.
   The animation decoders use s_animation_output to treat the position as a vector. */
struct real_quaternion_transform
{
	quaternionf rotation;
	point3f position;
	real scale;
};

/* A box along the axes, with its lower and upper bound on each. */
struct box3f
{
	real x0;
	real x1;
	real y0;
	real y1;
	real z0;
	real z1;
};

enum { k_box3f_corner_count = 8 };

union vector2f;

/* Blends rotations from first at 0 to second at 1, then normalizes. A negative dot product
   flips second for the shorter arc. If the squared length of the blend is 0, the result is the
   identity rotation. */
void __fastcall quaternion_blend_linear(
	quaternionf const *first, quaternionf const *second, quaternionf *out, real fraction);

/* Blends with sine weights without normalizing. A negative dot product keeps the longer
   angle but negates second's weight, so even unit inputs can give a nonunit result.
   If the sine's magnitude is below 0.0001, rounds and clamps the fraction to 0 or 1
   and takes that endpoint without a sign change. */
void __fastcall quaternion_blend_spherical(
	quaternionf const *first, quaternionf const *second, quaternionf *out, real fraction);

/* Rotates a point by a unit quaternion. */
void __fastcall quaternion_rotate_point(quaternionf const *rotation, point3f const *point, point3f *out);

/* Applies inner and then outer. The output may replace either input. */
void __fastcall quaternion_transform_multiply(
	real_quaternion_transform const *outer, real_quaternion_transform *out,
	real_quaternion_transform const *inner);

/* Inverts a transform. A scale of 0, which has no inverse, becomes 10000. */
void __fastcall quaternion_transform_invert(
	real_quaternion_transform const *in, real_quaternion_transform *out);

/* Writes yaw (i) and pitch (j) in radians and returns angles. Yaw runs from -pi to pi,
   pitch from -pi/2 to pi/2. */
vector2f *__fastcall vector3f_get_yaw_and_pitch(vector2f *angles, vector3f const *direction);

/* Returns squared distance to the segment. A length of 0.01 or less counts as just the start point. */
real __fastcall point_to_segment_distance_squared(
	point3f const *point, point3f const *segment_start, vector3f const *displacement);

/* Returns 1 if the test finds two segment points within radius of each other, otherwise 0.
   Each vector runs from start to end. The test finds the closest points on the two infinite lines.
   If both lie on their segments, it compares their distance with radius.
   If either lies beyond a segment end, the test centers a sphere of the given radius on that end.
   A sphere test passes if the other segment starts inside or enters before its far end.
   If both ends need testing, either test is enough.
   If the cross product's squared length is below 0.0001, as for nearly parallel segments and some
   short ones, the test does not use the lines. It projects both ends of each segment onto the other,
   clamps the projections to that segment and takes their midpoint. A segment of length 0.01 or less
   uses its start instead. The distance between these two points is compared with radius.
   This approximation can miss a close pair even at right angles.
   A distance of exactly radius counts except in the sphere tests. */
long __fastcall segments_are_within_radius(
	point3f const *first_start, vector3f const *first_vector,
	point3f const *second_start, vector3f const *second_vector, real radius);

/* Returns t where origin + t * direction enters the sphere, or k_real_max for a miss or tangent.
   Returns 0 from inside or from the surface pointing inward.
   From the surface or outside, a ray pointing away gives k_real_max. */
real __fastcall ray_get_sphere_entry(
	point3f const *origin, vector3f const *direction, point3f const *center, real radius);

/* Returns true if the point is less than 0.01 from the triangle plane and its projection
   passes the area and edge tests. Projection drops the coordinate where the normal has
   its largest absolute component. Twice the projected triangle's area must exceed 0.0001.
   Outside an edge, twice the area formed by that edge and the projected point must be
   below 0.0001 at AB and AC or at most 0.0001 at BC. The distance allowed depends on edge length.
   Only a hit writes the weights. In the projection the point is
   A + weight_b * (B - A) + weight_c * (C - A). */
bool __fastcall point_is_on_triangle(
	point3f const *point, point3f const *vertex_a, point3f const *vertex_b, point3f const *vertex_c,
	real *weight_b, real *weight_c);

/* Lists the eight corners of a box and returns 8. The x bound changes fastest, then y, then z. The array
   must hold eight points, because maximum_vertex_count is not looked at. */
long __fastcall box3f_get_corners(box3f const *box, long maximum_vertex_count, point3f vertices[]);

/* Returns the squared distance between segments. Each vector runs from start to end.
   If a closest point on either infinite line lies beyond an end, the function tests
   that end against the other segment. It takes the lesser distance when both ends
   need testing. Each test treats a segment of length 0.01 or less as its start.
   If the squared length of the vectors' cross product is below 0.0001, the function
   instead uses the midpoints of the projections described above segments_are_within_radius.
   Using a short segment's start and using the midpoints can both overestimate the distance,
   even for short segments at right angles. */
real __fastcall segment_to_segment_distance_squared(
	point3f const *first_start, vector3f const *first_vector,
	point3f const *second_start, vector3f const *second_vector);

#endif
