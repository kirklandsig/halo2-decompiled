/* Angles between vectors, in radians, and vectors perpendicular to a given one. */

#ifndef VECTOR_ANGLE_AND_PERPENDICULAR_H
#define VECTOR_ANGLE_AND_PERPENDICULAR_H

#include "base_definitions.h"

union vector2f;
union vector3f;

/* Returns the angle from one planar unit vector to another. Clockwise is negative. Opposite vectors give pi. */
real __fastcall vector2f_signed_angle_between(vector2f const *from, vector2f const *to);

/* Returns the angle between two flat vectors of any length, or 0 when one has no length. It works from the
   cosine of twice the angle, which needs no square root. A negative dot product selects the
   supplementary angle, so the result ranges from 0 to pi. */
real __fastcall vector2f_angle_between(vector2f const *first, vector2f const *second);

/* Returns the angle between two vectors of any length, or 0 when one has no length. It works like
   vector2f_angle_between. */
real __fastcall vector3f_angle_between(vector3f const *first, vector3f const *second);

/* Returns the angle between two unit vectors, and exactly 0 when their bits match. */
real __fastcall unit_vector3f_angle_between(vector3f const *first, vector3f const *second);

/* Writes an unnormalized perpendicular and returns out. Only a zero input gives zero.
   Use separate storage for the result. */
vector3f *__fastcall vector3f_get_any_perpendicular(vector3f const *vector, vector3f *out);

/* Writes the perpendicular closest to world up and returns out. The forward vector must have unit length.
   If its horizontal component has length below 0.0001, uses world forward crossed with forward instead. */
vector3f *__fastcall vector3f_get_up_for_forward(vector3f const *forward, vector3f *out);

#endif
