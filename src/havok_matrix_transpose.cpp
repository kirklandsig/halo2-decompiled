// @flags /O2 /GL-
// Havok transposes a 3x3 matrix and clears the fourth float of each destination column.
#include "havok_matrix_transpose.h"

// The source and destination must be distinct because each pair of writes still reads the source.
// @retail 0x2da7a0
void c_havok_transposed_matrix::set_transpose(const c_havok_transposed_matrix &other)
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
