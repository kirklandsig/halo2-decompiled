/* Animation and cameras use transforms with three axes, uniform scale and a position. The renderer also rotates
   the directional lighting at a point. */

#ifndef MATRIX4X3_H
#define MATRIX4X3_H

#include "base_definitions.h"

struct transform4x3f;
union point3f;
union vector3f;
struct matrix3x3;
union quaternionf;
struct rigid_transform_scaled;
struct plane3f;

extern quaternionf *g_real_math_identity_quaternion;

/* The inverse assumes perpendicular unit axes and can replace the input. Zero scale gives all zeros. */
void __fastcall matrix4x3_invert(transform4x3f const *in, transform4x3f *out);

/* Builds a translation with unit scale and identity axes. */
void __fastcall matrix4x3_from_position(point3f const *position, transform4x3f *out);

/* Builds a frame at the origin with unit scale. The caller supplies perpendicular unit vectors. Up crossed with
   forward gives left. */
void __fastcall matrix4x3_from_forward_and_up(transform4x3f *out, vector3f const *forward, vector3f const *up);

/* The rotation takes one unit direction to another. Opposite directions need a half turn around a
   perpendicular axis because their cross product is zero. */
void __fastcall matrix4x3_rotation_between_vectors(
	transform4x3f *matrix, vector3f const *source_direction, vector3f const *target_direction);

/* Builds a frame at the origin with unit scale. Applies yaw, pitch and roll in radians about the fixed
   axes Z, negative Y and X, in that order. */
void __fastcall matrix4x3_from_euler_angles(real yaw, real pitch, real roll, transform4x3f *out);

/* The quaternion need not have unit length. A squared length of 0.0001 or less gives the identity. */
matrix3x3 *__fastcall matrix3x3_from_quaternion(matrix3x3 *out, quaternionf const *quaternion);

/* Two opposite quaternions give the same rotation. This conversion chooses a nonnegative real part. */
quaternionf *__fastcall quaternion_from_matrix3x3(matrix3x3 const *matrix, quaternionf *out);

/* Places a frame with unit scale at position. The forward and up axes must be perpendicular unit vectors. */
void __fastcall matrix4x3_from_position_and_axes(
	transform4x3f *out, point3f const *position, vector3f const *forward, vector3f const *up);

/* Places the quaternion rotation at position with unit scale. */
void __fastcall matrix4x3_from_position_and_quaternion(
	transform4x3f *out, point3f const *position, quaternionf const *rotation);

/* Animation stores each node's rotation as a quaternion. This expands it into three axes and carries the
   position and scale over unchanged. */
void __stdcall matrix4x3_from_orientation(transform4x3f *out, rigid_transform_scaled const *orientation);

/* Converts the axes to a quaternion and copies the position and scale into the animation pose. */
void __fastcall orientation_from_matrix4x3(transform4x3f const *matrix, rigid_transform_scaled *out);

/* For a unit normal, the origin of this frame is the point on the plane nearest the world origin. Its up
   axis follows the normal. */
void __fastcall matrix4x3_on_plane(plane3f const *plane, transform4x3f *out);

/* The camera uses the shortest rotation between two frames. The result points along the rotation axis and its
   length is the angle in radians, at most half a turn. */
vector3f *__fastcall matrix4x3_rotation_between(transform4x3f const *from, transform4x3f const *to, vector3f *out);

/* Rotates one color of lighting and returns result. Supply separate arrays for coefficients and result.
   rotation holds the forward, left and up axes. Orders up to 2 use four coefficients, order 3 uses nine
   and higher orders use sixteen. The constant term stays unchanged. */
real *__fastcall spherical_harmonics_rotate(
	real *result, real const *rotation, real const *coefficients, unsigned long order);

#endif
