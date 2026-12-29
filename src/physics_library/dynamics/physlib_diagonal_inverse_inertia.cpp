// @flags /O2 /GL-
// The local inverse inertia matrix has the stored inverse moments on its diagonal.
#include "physlib_diagonal_motion.h"
#include <xmmintrin.h>

// Writes the three columns of the body's local inverse inertia matrix, with zeros off the diagonal.
// The third component passes through an integer to match the original's code.
// @retail 0x31ab30
void c_physlib_diagonal_inertia_motion::inverse_inertia_local(__m128 *columns) const
{
	int z_bits = *((int *)&diagonal[2]);
	float x = diagonal[0];
	float y = diagonal[1];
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
