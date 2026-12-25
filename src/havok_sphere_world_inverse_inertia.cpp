// @flags /O2 /GL-
// A sphere has the same inverse inertia about every axis, so its world matrix needs no rotation.
// Both accessors put the stored inverse inertia on the diagonal of a 3 by 3 matrix.
#include "sphere_motion.h"
#include <xmmintrin.h>

inline void havok_sphere_set_diagonal_matrix(__m128 *columns, float x, float y, float z)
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
void c_havok_sphere_motion::inverse_inertia_local(__m128 *columns) const
{
	havok_sphere_set_diagonal_matrix(columns, inverse_inertia, inverse_inertia, inverse_inertia);
}

void c_havok_sphere_motion::inverse_inertia_world(__m128 *out) const
{
	c_havok_sphere_motion::inverse_inertia_local(out);
}
