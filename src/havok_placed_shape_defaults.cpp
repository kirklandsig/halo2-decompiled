// @flags /O2 /GL-
// Havok (third-party physics library): a description with a transform, built
// as the identity.
#include "havok_world_object_descriptions.h"

// the unit matrix
inline void __cdecl havok_query_rotation_set_identity(__m128 &first, __m128 &second, __m128 &third)
{
	first = _mm_setzero_ps();
	second = _mm_setzero_ps();
	third = _mm_setzero_ps();
	first.m128_f32[0] = 1.0f;
	second.m128_f32[1] = 1.0f;
	third.m128_f32[2] = 1.0f;
}

// the transform that moves nothing
inline void __cdecl havok_query_transform_set_identity(s_havok_query_transform &transform)
{
	havok_query_rotation_set_identity(transform.rotation.column[0], transform.rotation.column[1], transform.rotation.column[2]);
	transform.translation = _mm_setzero_ps();
}

// Extends the query volume settings with a transform initialized to the identity.
// @retail 0x315ba0
s_havok_placed_shape_description::s_havok_placed_shape_description()
{
	havok_query_transform_set_identity(transform);
}
