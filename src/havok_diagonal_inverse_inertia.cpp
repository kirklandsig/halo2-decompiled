// @flags /O2 /GL-
// This motion builds the 3 by 3 inverse inertia matrix in body coordinates. Despite its name,
// inertia_world copies the diagonal without rotating it into world coordinates.
#include "havok_diagonal_motion.h"
#include <xmmintrin.h>

// The third component passes through an integer to match the original's code.
// @retail 0x31ab30
void c_havok_diagonal_inertia_motion::inertia_world(__m128 *rows) const
{
	int z = *((int *)&diagonal[2]);
	float x = diagonal[0];
	float y = diagonal[1];
	float *first_row = (float *)&rows[0];
	float *second_row = (float *)&rows[1];
	float *r2 = (float *)&rows[2];
	__m128 zero = _mm_setzero_ps();
	_mm_store_ps((float *)&rows[0], zero);
	_mm_store_ps((float *)&rows[1], zero);
	_mm_store_ps((float *)&rows[2], zero);
	first_row[0] = x;
	second_row[1] = y;
	*(float *)&r2[2] = *(float *)&z;
}
