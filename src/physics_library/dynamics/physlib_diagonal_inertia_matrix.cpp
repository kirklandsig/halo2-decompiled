// @flags /O2 /GL-
// The solver uses 128 bytes per motion record. The body stores inverse moments of inertia, so the
// diagonal of its 3 by 3 inertia matrix contains their reciprocals.
#include "physlib_diagonal_motion.h"
#include <xmmintrin.h>

// Returns the size in bytes of one body's solver record.
// @retail 0x31aac0
long c_motion_dispatch::output_size()
{
	return sizeof(s_physlib_motion_output);
}

// Writes the three columns of the body's local inertia matrix, with zeros off the diagonal.
// The third component passes through an integer to match the original's code.
// @retail 0x31aad0
void c_physlib_diagonal_inertia_motion::inertia(__m128 *columns) const
{
	float x = 1.0f / diagonal[0];
	float y = 1.0f / diagonal[1];
	float z = 1.0f / diagonal[2];
	int z_bits = *(int *)&z;
	float *first_column = (float *)&columns[0];
	float *second_column = (float *)&columns[1];
	float *third_column = (float *)&columns[2];
	__m128 zero = _mm_setzero_ps();
	_mm_store_ps((float *)&columns[0], zero);
	_mm_store_ps((float *)&columns[1], zero);
	_mm_store_ps((float *)&columns[2], zero);
	first_column[0] = x;
	second_column[1] = y;
	third_column[2] = *(float *)&z_bits;
}
