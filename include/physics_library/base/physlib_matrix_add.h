/* Add 3x3 matrices when combining inertia tensors. The addition includes the fourth float of each column. */

#ifndef PHYSLIB_MATRIX_ADD_H
#define PHYSLIB_MATRIX_ADD_H

#include <xmmintrin.h>

class c_physlib_matrix_sum
{
public:
	__m128 columns[3];

	void add(const c_physlib_matrix_sum &other);
};

#endif
