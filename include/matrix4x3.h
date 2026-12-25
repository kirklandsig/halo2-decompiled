/* A transform places a local frame in the world with a uniform scale, three axes and a position. */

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

/* The inverse assumes perpendicular unit axes and can replace the input. Zero scale gives all zeros. */
void __fastcall matrix4x3_invert(transform4x3f const *in, transform4x3f *out);

void __fastcall matrix4x3_from_position(point3f const *position, transform4x3f *out);

/* The caller supplies perpendicular unit vectors. The cross product of up and forward gives left. */
void __fastcall matrix4x3_from_forward_and_up(transform4x3f *out, vector3f const *forward, vector3f const *up);

/* The rotation takes one unit direction to another. Opposite directions need a half turn around a
   perpendicular axis because their cross product is zero. */
void __fastcall matrix4x3_rotation_between_vectors(
	transform4x3f *matrix, vector3f const *source_direction, vector3f const *target_direction);

/* The angles a, b and c are yaw, pitch and roll in radians. The rotation applies them in that order. */
void __fastcall matrix4x3_from_euler_angles(real a, real b, real c, transform4x3f *out);

/* The quaternion need not have unit length. A squared length of 0.0001 or less gives the identity. */
matrix3x3 *__fastcall matrix3x3_from_quaternion(matrix3x3 *out, quaternionf const *q);

/* Two opposite quaternions give the same rotation. This conversion chooses a nonnegative real part. */
quaternionf *__fastcall quaternion_from_matrix3x3(matrix3x3 const *matrix, quaternionf *out);

void __fastcall matrix4x3_from_position_and_axes(
	transform4x3f *out, point3f const *position, vector3f const *forward, vector3f const *up);
void __fastcall matrix4x3_from_position_and_quaternion(
	transform4x3f *out, point3f const *position, quaternionf const *rotation);

/* Animation stores each node's rotation as a quaternion. This expands it into three axes and carries the
   position and scale over unchanged. */
void __stdcall matrix4x3_from_orientation(transform4x3f *out, rigid_transform_scaled const *orientation);

void __fastcall orientation_from_matrix4x3(transform4x3f const *matrix, rigid_transform_scaled *out);

/* For a unit normal, the origin of this frame is the point on the plane nearest the world origin. Its up
   axis follows the normal. */
void __fastcall matrix4x3_on_plane(plane3f const *plane, transform4x3f *out);

/* The camera uses the shortest rotation from a to b. The result points along the rotation axis and its
   length is the angle in radians, at most half a turn. */
vector3f *__fastcall matrix4x3_rotation_between(transform4x3f const *a, transform4x3f const *b, vector3f *out);

/* Rotation leaves the constant lighting coefficient unchanged. */
real *__fastcall spherical_harmonics_rotate(
	real *result, real const *rotation, real const *coefficients, unsigned long order);

extern quaternionf *g_real_math_identity_quaternion;

#endif
