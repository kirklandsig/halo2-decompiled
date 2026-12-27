// @flags /O2 /GL-
// An impulse changes the sphere's linear velocity by the impulse divided by its mass.
// The offset from the centre determines how much spin the impulse adds.
#include "havok_shuffle_orders.h"
#include "sphere_motion.h"
#include <xmmintrin.h>

inline __m128 havok_sphere_impulse_splat(float value)
{
	__m128 single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_shuffle_splat_x);
}

inline __m128 havok_sphere_impulse_cross(__m128 const &a, __m128 const &b)
{
	return _mm_sub_ps(
		_mm_mul_ps(_mm_shuffle_ps(a, a, k_shuffle_yzx), _mm_shuffle_ps(b, b, k_shuffle_zxy)),
		_mm_mul_ps(_mm_shuffle_ps(a, a, k_shuffle_zxy), _mm_shuffle_ps(b, b, k_shuffle_yzx)));
}

// Applies the impulse immediately at a world point. The arm runs from the centre of mass to that point.
// @retail 0x319b20
void c_havok_sphere_motion::apply_impulse_at(const __m128 &impulse, const __m128 &point)
{
	linear_velocity.add_product(havok_sphere_impulse_splat(inverse_mass), impulse);
	__m128 const arm = _mm_sub_ps(point, position);
	angular_velocity.add_product(havok_sphere_impulse_splat(inverse_inertia), havok_sphere_impulse_cross(arm, impulse));
}
