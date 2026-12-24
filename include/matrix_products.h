/* These operations move points and displacements between local and world coordinates.
   Only points pick up the translation. The inverse vector operation requires nonzero scale. */

#ifndef MATRIX_PRODUCTS_H
#define MATRIX_PRODUCTS_H

#include "real_math_types.h"

matrix3x3 *matrix3x3_swap_rows_and_columns(matrix3x3 const *in, matrix3x3 *out);
point3f *transform4x3f_apply_point(transform4x3f const *matrix, point3f const *point, point3f *result);
vector3f *matrix4x3_turn_and_scale_vector(transform4x3f const *matrix, vector3f const *vector, vector3f *out);
point3f *matrix4x3_unapply_point(transform4x3f const *matrix, point3f const *point, point3f *out);
vector3f *matrix4x3_unapply_vector(transform4x3f const *matrix, vector3f const *vector, vector3f *out);

#endif
