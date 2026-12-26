/* These operations move points and displacements between local and world coordinates.
   Only points pick up the translation. The inverse vector operation requires nonzero scale. */

#ifndef MATRIX_PRODUCTS_H
#define MATRIX_PRODUCTS_H

#include "base_definitions.h"
#include "real_math_types.h"

enum
{
	_matrix_axis_forward = 0,
	_matrix_axis_left,
	_matrix_axis_up,
	k_matrix3x3_axis_count
};

matrix3x3 *matrix3x3_swap_rows_and_columns(matrix3x3 const *in, matrix3x3 *out);
point3f *transform4x3f_apply_point(transform4x3f const *matrix, point3f const *point, point3f *result);
vector3f *matrix4x3_turn_and_scale_vector(transform4x3f const *matrix, vector3f const *vector, vector3f *out);
point3f *matrix4x3_unapply_point(transform4x3f const *matrix, point3f const *point, point3f *out);
vector3f *matrix4x3_unapply_vector(transform4x3f const *matrix, vector3f const *vector, vector3f *out);

/* The caller supplies perpendicular unit vectors. The cross product of up and forward gives left. */
matrix3x3 *__fastcall matrix3x3_from_axes(matrix3x3 *out, vector3f const *forward, vector3f const *up);

matrix3x3 *__fastcall matrix3x3_concatenate(matrix3x3 const *right, matrix3x3 const *left, matrix3x3 *out);
vector3f *__fastcall matrix3x3_apply_to_vector(matrix3x3 const *matrix, vector3f const *vector, vector3f *out);

/* The angles are in radians. Roll turns the left and up axes around the chosen forward direction. */
matrix3x3 *__fastcall matrix3x3_from_euler_angles(real yaw, real pitch, real roll, matrix3x3 *out);

/* The caller supplies the nonzero determinant. The inverse can replace the input matrix. */
matrix3x3 *__fastcall matrix3x3_adjugate_over_determinant(matrix3x3 const *in, real determinant, matrix3x3 *out);

/* The same scaled axes and translation apply to every point. The source and destination can be the same
   array, as when transforming the four corners of a decal. */
int __stdcall matrix4x3_apply_to_point_array(
	transform4x3f const *matrix, long count, point3f const *source, point3f *destination);

/* Applies inner first, then outer. Either input can hold the result. */
int __fastcall matrix4x3_concatenate(transform4x3f const *outer, transform4x3f const *inner, transform4x3f *result);

/* Decals and visibility tests convert a plane to local coordinates in place. Both the normal and distance
   take the inverse scale. Zero scale clears only the distance before the division. */
plane3f *__fastcall matrix4x3_unapply_plane(transform4x3f const *matrix, plane3f const *plane, plane3f *out);

#endif
