/* Compare the three axes of two rotations with a common tolerance.
   This header also defines the Boolean result type shared by the physics library's tests and the
   constants that select one vector component to copy into all four lanes. */

#ifndef PHYSLIB_MATRIX_COMPARE_H
#define PHYSLIB_MATRIX_COMPARE_H
#include <xmmintrin.h>

enum
{
	k_physlib_matrix_columns = 3,
	k_physlib_matrix_lane_count = 4
};

/* The motion and joint solvers broadcast one component to all four lanes before scaling a column. */
#define k_physlib_splat_x 0
#define k_physlib_splat_y 0x55
#define k_physlib_splat_z 0xaa
#define k_physlib_splat_w 0xff

/* Collision filters, constraints and matrix tests return their answer in this record. */
struct s_physlib_bool_result
{
	bool value;

	s_physlib_bool_result(bool result)
	{
		value = result;
	}
};

/* The rotation in a query transform stores one axis per column. */
struct s_physlib_comparable_matrix
{
	__m128 column[k_physlib_matrix_columns];

	/* Return true if no corresponding x, y or z values differ by more than the tolerance.
	   Equality at the limit passes. */
	s_physlib_bool_result equal_within(s_physlib_comparable_matrix const &other, float tolerance) const;
};

#endif
