// @flags /O2 /GL-
// Sphere motion uses the same inertia about every axis, so only the diagonal entries are nonzero.
// Each diagonal entry is the reciprocal of the stored inverse inertia.
#include "sphere_motion.h"
#include <xmmintrin.h>

// @retail 0x319a20
void c_physlib_sphere_motion::inertia(__m128 *columns) const
{
	float scalar_inertia = 1.0f / inverse_inertia;
	columns[0] = _mm_setzero_ps();
	columns[1] = _mm_setzero_ps();
	columns[2] = _mm_setzero_ps();
	columns[0].m128_f32[0] = scalar_inertia;
	columns[1].m128_f32[1] = scalar_inertia;
	columns[2].m128_f32[2] = scalar_inertia;
}

void c_physlib_sphere_motion::inertia_in_world_space(__m128 *out) const
{
	c_physlib_sphere_motion::inertia(out);
}
