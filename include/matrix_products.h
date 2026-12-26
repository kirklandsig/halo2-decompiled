/* Rotations and transforms between local and world coordinates. Points take the translation and displacements
   use only the rotation and scale. Each pointer result is the output passed in. */

#ifndef MATRIX_PRODUCTS_H
#define MATRIX_PRODUCTS_H

#include "base_definitions.h"
#include "real_math_types.h"

/* The axes of a matrix in the order in which it holds them. */
enum
{
	_matrix_axis_forward = 0,
	_matrix_axis_left,
	_matrix_axis_up,
	k_matrix3x3_axis_count
};

/* Transposes the matrix, reversing a rotation. The result can replace the input. */
matrix3x3 *matrix3x3_swap_rows_and_columns(matrix3x3 const *in, matrix3x3 *out);

/* Scales, rotates and translates a point, optionally in place. */
point3f *transform4x3f_apply_point(transform4x3f const *matrix, point3f const *point, point3f *out);

/* Scales and rotates a displacement, optionally in place. */
vector3f *matrix4x3_turn_and_scale_vector(transform4x3f const *matrix, vector3f const *vector, vector3f *out);

/* Converts a world point to local coordinates. Zero scale gives the local origin. */
point3f *matrix4x3_unapply_point(transform4x3f const *matrix, point3f const *point, point3f *out);

/* Converts a world displacement to local coordinates. Requires nonzero scale. */
vector3f *matrix4x3_unapply_vector(transform4x3f const *matrix, vector3f const *vector, vector3f *out);

/* Builds a rotation from its forward and up axes. The caller supplies perpendicular unit vectors. The cross product
   of up and forward gives left. */
matrix3x3 *__fastcall matrix3x3_from_axes(matrix3x3 *out, vector3f const *forward, vector3f const *up);

/* Combines two rotations into one that applies left first, then right. Either input can hold the result. */
matrix3x3 *__fastcall matrix3x3_concatenate(matrix3x3 const *right, matrix3x3 const *left, matrix3x3 *out);

/* Applies the rotation in place or to a separate output vector. */
vector3f *__fastcall matrix3x3_apply_to_vector(matrix3x3 const *matrix, vector3f const *vector, vector3f *out);

/* Builds a rotation from yaw, pitch and roll in radians. Yaw gives the horizontal direction of forward and pitch its
   elevation. Roll turns the left and up axes around that forward direction. In matrix4x3_from_euler_angles roll can
   change forward as well. */
matrix3x3 *__fastcall matrix3x3_from_euler_angles(real yaw, real pitch, real roll, matrix3x3 *out);

/* Inverts a matrix. The caller supplies the nonzero determinant. The inverse can replace the input matrix. */
matrix3x3 *__fastcall matrix3x3_adjugate_over_determinant(matrix3x3 const *in, real determinant, matrix3x3 *out);

/* Transforms count points in order. The arrays can coincide. A nonpositive count writes nothing. Callers use
   the destination array and ignore the integer result. */
int __stdcall matrix4x3_apply_to_point_array(
	transform4x3f const *matrix, long count, point3f const *source, point3f *destination);

/* Combines two transforms into one that applies inner first, then outer. Either input can hold the result. Callers
   use the output transform and ignore the integer result. */
int __fastcall matrix4x3_concatenate(transform4x3f const *outer, transform4x3f const *inner, transform4x3f *result);

/* Converts a plane to local coordinates, optionally in place. Supply a nonzero scale. The function divides
   both the normal and the translated distance by the scale. At zero scale it clears the distance but still
   divides by zero when computing the normal. */
plane3f *__fastcall matrix4x3_unapply_plane(transform4x3f const *matrix, plane3f const *plane, plane3f *out);

#endif
