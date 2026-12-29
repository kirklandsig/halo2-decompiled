// @flags /O2 /GL-
// The physics library adds matrices column by column when summing inertia tensors. Each addition
// includes the fourth float of the column.
#include "physlib_matrix_add.h"

// @retail 0x2da880
void c_physlib_matrix_sum::add(const c_physlib_matrix_sum &other)
{
	columns[0] = _mm_add_ps(columns[0], other.columns[0]);
	columns[1] = _mm_add_ps(columns[1], other.columns[1]);
	columns[2] = _mm_add_ps(columns[2], other.columns[2]);
}
