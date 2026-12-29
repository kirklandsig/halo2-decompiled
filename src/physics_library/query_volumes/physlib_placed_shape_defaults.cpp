// @flags /O2 /GL-
// A placed query volume description starts at the origin with no rotation.
#include "physlib_world_object_descriptions.h"

inline void __cdecl physlib_query_rotation_set_identity(__m128 &first, __m128 &second, __m128 &third)
{
	first = _mm_setzero_ps();
	second = _mm_setzero_ps();
	third = _mm_setzero_ps();
	first.m128_f32[0] = 1.0f;
	second.m128_f32[1] = 1.0f;
	third.m128_f32[2] = 1.0f;
}

inline void __cdecl physlib_query_transform_set_identity(s_physlib_query_transform &transform)
{
	physlib_query_rotation_set_identity(transform.rotation.column[0], transform.rotation.column[1], transform.rotation.column[2]);
	transform.translation = _mm_setzero_ps();
}

// @retail 0x315ba0
s_physlib_placed_shape_description::s_physlib_placed_shape_description()
{
	physlib_query_transform_set_identity(transform);
}
