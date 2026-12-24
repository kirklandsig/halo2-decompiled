// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include <xmmintrin.h>

struct s_havok_rotation_quaternion
{
	__m128 components;
	void havok_quaternion_normalize();
};

// Scales all four components of a rotation quaternion to give it unit length.
// @retail 0x1d8d60
void s_havok_rotation_quaternion::havok_quaternion_normalize()
{
	__m128 local_0 = components;
	__m128 local_1 = _mm_mul_ps(local_0, local_0);
	__m128 local_2 = _mm_add_ps(_mm_shuffle_ps(local_1, local_1, 0x4e), local_1);
	local_2 = _mm_add_ps(local_2, _mm_shuffle_ps(local_2, local_2, 0xb1));
	__m128 local_3 = _mm_rsqrt_ss(local_2);
	__m128 local_4 = _mm_mul_ss(_mm_mul_ss(local_2, local_3), local_3);
	__m128 local_5 = _mm_sub_ss(_mm_set_ss(3.0f), local_4);
	__m128 local_6 = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), local_3), local_5);
	components = _mm_mul_ps(_mm_shuffle_ps(local_6, local_6, 0), local_0);
}
