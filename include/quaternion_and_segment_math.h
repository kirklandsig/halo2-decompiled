/* Blends rotations, combines and inverts transforms, and finds distances between points and segments.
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

/* Blends from first at fraction 0 to second at 1, then normalizes. A negative dot product
   flips the sign of second to take the shorter arc. */
void __fastcall quaternion_blend_linear(
	quaternionf const *first, quaternionf const *second, quaternionf *out, real fraction);

/* Blends without normalizing. A negative dot product keeps the longer angle
   and reverses the weight of second.
   If the sine of the angle has magnitude below 0.0001, rounds the fraction and clamps it
   to 0 or 1 to choose an endpoint without a sign change. */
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

/* Returns 1 if the segments come within radius of each other, otherwise 0.
   The vectors run from start to end. If a closest point on either infinite line lies
   beyond an end of its segment, the test centers a sphere of the given radius on that end.
   The other segment must start inside the sphere or enter it before its far end.
   Exactly one radius counts except in these sphere tests.
   If the squared length of the vectors' cross product is below 0.0001, the test projects
   both ends of each segment onto the other. It moves projections beyond an end back to
   that end and takes the midpoint of the two projections on each segment. A segment
   of length 0.01 or less uses its start instead. The two chosen points can be farther
   apart than the closest points, even for short segments at right angles. */
long __fastcall segments_are_within_radius(
	point3f const *first_start, vector3f const *first_vector,
	point3f const *second_start, vector3f const *second_vector, real radius);

/* Returns t where origin + t * direction enters the sphere. Returns 0 from inside and
   k_real_max for a miss, a tangent or a ray pointing away from the sphere. */
real __fastcall ray_get_sphere_entry(
	point3f const *origin, vector3f const *direction, point3f const *center, real radius);

/* Returns true if the point is less than 0.01 from the triangle plane and its projection
   passes the triangle's area and edge tests. The projection drops the coordinate with
   the largest absolute component of the normal.
   Twice the projected triangle's area must exceed 0.0001. The edge tests measure the
   error in twice the signed area formed by an edge and the projected point.
   The error must be less than 0.0001 at edges AB and AC. Edge BC allows exactly
   0.0001 as well. The corresponding distance depends on the edge length.
   Only a hit writes the projected point's weights for vertices B and C. */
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
   Both shortcuts can overestimate the distance, even for short segments at right angles. */
real __fastcall segment_to_segment_distance_squared(
	point3f const *first_start, vector3f const *first_vector,
	point3f const *second_start, vector3f const *second_vector);

#endif
