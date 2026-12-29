// @flags /O2 /GL-
// Sphere motion uses one inverse moment of inertia for every axis, so the local and world matrices are identical.
// Both accessors put the stored inverse inertia on the diagonal of a 3 by 3 matrix.
#include "sphere_motion.h"
#include <xmmintrin.h>

inline void physlib_sphere_set_diagonal_matrix(__m128 *columns, float x, float y, float z)
{
	__m128 zero = _mm_setzero_ps();
	_mm_store_ps((float *)&columns[0], zero);
	_mm_store_ps((float *)&columns[1], zero);
	_mm_store_ps((float *)&columns[2], zero);
	columns[0].m128_f32[0] = x;
	columns[1].m128_f32[1] = y;
	columns[2].m128_f32[2] = z;
}

// @retail 0x319af0
void c_physlib_sphere_motion::inverse_inertia_local(__m128 *columns) const
{
	physlib_sphere_set_diagonal_matrix(columns, inverse_inertia, inverse_inertia, inverse_inertia);
}

void c_physlib_sphere_motion::inverse_inertia_world(__m128 *out) const
{
	c_physlib_sphere_motion::inverse_inertia_local(out);
}
