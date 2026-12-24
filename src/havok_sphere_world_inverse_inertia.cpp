// @flags /O2 /GL-
// A sphere has the same inverse inertia about every axis, so its world matrix needs no rotation.
// Both accessors put the stored inverse inertia on the diagonal of a 3 by 3 matrix.
#include "sphere_motion.h"
#include <xmmintrin.h>

inline void havok_sphere_set_diagonal_matrix(__m128 *rows, float x, float y, float z)
{
	__m128 zero = _mm_setzero_ps();
	_mm_store_ps((float *)&rows[0], zero);
	_mm_store_ps((float *)&rows[1], zero);
	_mm_store_ps((float *)&rows[2], zero);
	rows[0].m128_f32[0] = x;
	rows[1].m128_f32[1] = y;
	rows[2].m128_f32[2] = z;
}

// @retail 0x319af0
void c_havok_sphere_motion::inertia_world(__m128 *rows) const
{
	havok_sphere_set_diagonal_matrix(rows, value, value, value);
}

void c_havok_sphere_motion::inverse_inertia_world(__m128 *out) const
{
	c_havok_sphere_motion::inertia_world(out);
}
