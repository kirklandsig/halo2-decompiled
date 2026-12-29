// @flags /O2 /GL-
// The physics library transposes a 3x3 matrix and clears the fourth float of each destination column.
#include "physlib_matrix_transpose.h"

// Store the transpose of other and clear the fourth float of each destination column.
// The matrices must be distinct. For each pair of off-diagonal entries, the first write
// would overwrite the source of the second write if the matrices were the same.
// @retail 0x2da7a0
void c_physlib_transposed_matrix::set_transpose(const c_physlib_transposed_matrix &other)
{
	columns[0][0] = other.columns[0][0];
	columns[1][1] = other.columns[1][1];
	columns[2][2] = other.columns[2][2];
	columns[0][3] = 0.0f;
	columns[1][3] = 0.0f;
	columns[2][3] = 0.0f;
	columns[0][1] = other.columns[1][0];
	columns[1][0] = other.columns[0][1];
	columns[0][2] = other.columns[2][0];
	columns[2][0] = other.columns[0][2];
	columns[1][2] = other.columns[2][1];
	columns[2][1] = other.columns[1][2];
}
