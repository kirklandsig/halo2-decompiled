// @flags /O2 /GL-
#include "sphere_motion.h"
// Havok (third-party physics library): accumulating vectors into a body's
// sums.
#include <xmmintrin.h>

// @retail 0x319bb0
void class_311890::push_angular_change(const __m128 &vector)
{
	__m128 factor = _mm_set_ss(scale);
	factor = _mm_shuffle_ps(factor, factor, 0);
	scaled_sum = _mm_add_ps(scaled_sum, _mm_mul_ps(factor, vector));
}

// The first accumulated vector starts at +0xc0.
class class_319bb0
{
public:
	char unknown0[0xc0];
	__m128 sum;
	void add(const __m128 &vector);
};

// @retail 0x319bf0
void class_319bb0::add(const __m128 &vector)
{
	sum = _mm_add_ps(sum, vector);
}

void class_311890::add_force(__m128 const &vector)
{
	((class_319bb0 *)this)->add(vector);
}
