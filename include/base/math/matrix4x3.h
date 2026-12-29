/* Builds, inverts and converts transforms with three axes, uniform scale and a position, for animation and cameras.
   spherical_harmonics_rotate at the end rotates the directional lighting at a point for the renderer.
   The functions of matrix4x3.cpp that apply a transform to a point or a displacement, or undo it, are declared
   in matrix_products.h. */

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

/* Inverts a transform with perpendicular unit axes. The result can replace the input. Zero scale gives all zeros. */
void __fastcall matrix4x3_invert(transform4x3f const *in, transform4x3f *out);

/* Builds a translation with unit scale and identity axes. */
void __fastcall matrix4x3_from_position(point3f const *position, transform4x3f *out);

/* Builds a frame at the origin with unit scale. The caller supplies perpendicular unit vectors. Up crossed with
   forward gives left. */
void __fastcall matrix4x3_from_forward_and_up(transform4x3f *out, vector3f const *forward, vector3f const *up);

/* Builds a rotation that turns one unit direction toward another. Opposite directions need a half turn around a
   perpendicular axis because their cross product is zero. The rotation can then miss the target, because the axis
   chosen need not have unit length. */
void __fastcall matrix4x3_rotation_between_vectors(
	transform4x3f *matrix, vector3f const *source_direction, vector3f const *target_direction);

/* Builds a frame at the origin with unit scale. Applies yaw, pitch and roll in radians about the fixed
   axes Z, negative Y and X, in that order. Roll can change forward too, unlike in matrix3x3_from_euler_angles. */
void __fastcall matrix4x3_from_euler_angles(real yaw, real pitch, real roll, transform4x3f *out);

/* Converts a quaternion to a rotation matrix. The quaternion need not have unit length. A squared length of 0.0001
   or less gives the identity. */
matrix3x3 *__fastcall matrix3x3_from_quaternion(matrix3x3 *out, quaternionf const *quaternion);

/* Converts a rotation matrix to a quaternion. Two opposite quaternions give the same rotation. This conversion
   chooses the one whose w is not negative. */
quaternionf *__fastcall quaternion_from_matrix3x3(matrix3x3 const *matrix, quaternionf *out);

/* Places a frame with unit scale at position. The forward and up axes must be perpendicular unit vectors. */
void __fastcall matrix4x3_from_position_and_axes(
	transform4x3f *out, point3f const *position, vector3f const *forward, vector3f const *up);

/* Places the quaternion rotation at position with unit scale. */
void __fastcall matrix4x3_from_position_and_quaternion(
	transform4x3f *out, point3f const *position, quaternionf const *rotation);

/* Expands the pose of an animation node into a transform. The node's quaternion becomes three axes, and the position
   and scale carry over unchanged. */
void __stdcall matrix4x3_from_rigid_transform(transform4x3f *out, rigid_transform_scaled const *orientation);

/* Converts the axes to a quaternion and copies the position and scale into the animation pose. */
void __fastcall orientation_from_matrix4x3(transform4x3f const *matrix, rigid_transform_scaled *out);

/* Builds a frame that lies on a plane, with its up axis along the normal and forward in any direction within the
   plane. For a unit normal, the origin is the point on the plane nearest the world origin. */
void __fastcall matrix4x3_on_plane(plane3f const *plane, transform4x3f *out);

/* Computes the shortest rotation from the first frame to the second, for the camera. The result points along the
   rotation axis and its length is the angle in radians, at most half a turn. */
vector3f *__fastcall matrix4x3_rotation_between(transform4x3f const *from, transform4x3f const *to, vector3f *out);

/* Rotates the lighting at a point, for one color, and returns result. The coefficients are the weights of spherical
   harmonics, fixed functions of direction. The arrays for coefficients and result must be separate.
   rotation holds the forward, left and up axes. Functions of the same degree form a band, and order counts the
   bands, the constant one included. Orders up to 2 use four coefficients, order 3 uses nine
   and higher orders use sixteen. The constant term stays unchanged. */
real *__fastcall spherical_harmonics_rotate(
	real *result, real const *rotation, real const *coefficients, unsigned long order);

#endif
