/* Sets of three axes, the limiting and splitting of vectors, and the basic operations on quaternions. */

#ifndef VECTOR_BASIS_AND_QUATERNION_H
#define VECTOR_BASIS_AND_QUATERNION_H

#include "base_definitions.h"

union vector3f;
union quaternionf;

/* Builds perpendicular unit axes and writes the corrected up axis to out. */
void __fastcall axes_from_forward_and_up(
	vector3f const *in, vector3f const *up, vector3f *forward, vector3f *left, vector3f *out);

/* Returns true if a lies outside the cone about b and moves it to the nearest edge in out. */
bool __fastcall vector3f_limit_to_cone(
	vector3f const *a, vector3f *out, vector3f const *b, real sine, real cosine);

/* Splits the vector a into its part along the unit direction b (projection) and the rest (rejection).
   Either output may be null. To get the rejection, keep the projection separate from a. */
void __fastcall vector3f_split_along_direction(
	vector3f const *a, vector3f const *b, vector3f *projection, vector3f *rejection);

/* Scales a quaternion to length 1, or makes it the identity when it is zero. */
void __fastcall quaternion_make_unit(quaternionf *q);

/* Builds the quaternion that turns unit vector a into unit vector b. */
void __fastcall quaternion_from_two_directions(quaternionf *out, vector3f const *a, vector3f const *b);

/* Turns a quaternion into an axis and an angle of at most half a turn, in radians. */
void __fastcall quaternion_get_angle_and_axis(quaternionf const *q, real *angle, vector3f *axis);

/* Multiplies two quaternions (a times b); out may be either of them. */
void __fastcall quaternion_product(quaternionf const *a, quaternionf const *b, quaternionf *out);

extern real g_vector_full_turn_radians;
extern vector3f *g_real_math_down3d;

#endif
