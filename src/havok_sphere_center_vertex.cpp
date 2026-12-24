// @flags /O2 /GL-
// A sphere has one vertex at its local origin. The fourth component stores its radius.
#include <xmmintrin.h>

class c_havok_sphere_vertex_source
{
public:
	long field_0;
	long field_4;
	long field_8;
	float radius;

	__m128 *havok_sphere_get_vertices(__m128 *out) const;
};

// @retail 0x2defb0
__m128 *c_havok_sphere_vertex_source::havok_sphere_get_vertices(__m128 *out) const
{
	__m128 value;
	value.m128_f32[3] = radius;
	value.m128_f32[0] = 0.0f;
	value.m128_f32[1] = 0.0f;
	value.m128_f32[2] = 0.0f;
	*out = value;
	return out;
}
