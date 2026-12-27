/* Sets of three axes, the limiting and splitting of vectors, and rotations represented by quaternions
   (a three-component vector and a scalar). */

#ifndef VECTOR_BASIS_AND_QUATERNION_H
#define VECTOR_BASIS_AND_QUATERNION_H

#include "base_definitions.h"

union vector3f;
union quaternionf;

/* A full turn in radians and the world down axis. */
extern real g_vector_full_turn_radians;
extern vector3f *g_real_math_down3d;

/* Builds perpendicular unit axes. A forward vector shorter than 0.0001 defaults to world forward.
   If up gives too short a left axis, retries with world up or, near vertical, world forward. */
void __fastcall axes_from_forward_and_up(
	vector3f const *forward_in, vector3f const *up_in,
	vector3f *forward_out, vector3f *left_out, vector3f *up_out);

/* Limits a direction to a cone and returns true if the direction lies outside the cone.
   Copies a direction inside the cone or on its rim to out and returns false.
   For an outside direction, writes the nearest direction on the rim to out unless the cross product
   of the inputs is shorter than 0.0001. In that case, as for opposite directions, the choice on the rim
   is arbitrary. Both inputs are unit vectors, and either can hold the result.
   The sine and cosine give the cone half-angle. */
bool __fastcall vector3f_limit_to_cone(
	vector3f const *vector, vector3f *out, vector3f const *cone_axis, real sine, real cosine);

/* Splits the vector into its part along the unit direction (projection) and the rest (rejection).
   Either output may be null. To get the rejection, keep the projection separate from vector. */
void __fastcall vector3f_split_along_direction(
	vector3f const *vector, vector3f const *direction, vector3f *projection, vector3f *rejection);

/* Scales a quaternion to length 1, or makes it the identity when it is zero. */
void __fastcall quaternion_make_unit(quaternionf *quaternion);

/* Builds the quaternion that rotates one unit direction into another. For nearly opposite directions
   the result is a half turn about an unnormalized perpendicular to from. In this case the
   quaternion itself may have nonunit length. */
void __fastcall quaternion_from_two_directions(quaternionf *out, vector3f const *from, vector3f const *to);

/* Writes the rotation angle in radians to angle and the rotation axis to axis.
   For angles greater than half a turn, gives the shorter turn about the opposite axis.
   Scales the axis to unit length unless the quaternion's vector part is shorter than 0.0001.
   A shorter vector part keeps its length and counts as zero in the angle calculation. */
void __fastcall quaternion_get_angle_and_axis(quaternionf const *quaternion, real *angle, vector3f *axis);

/* Stores left times right in out, which may be either input. */
void __fastcall quaternion_product(quaternionf const *left, quaternionf const *right, quaternionf *out);

#endif
