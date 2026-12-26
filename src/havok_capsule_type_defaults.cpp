// @flags /O2 /GL- /GX
// The default description of a capsule.
#include <new>
#include <xmmintrin.h>
#include "havok_capsule_type_defaults.h"

struct s_havok_shape_description
{
	long user_value;

	s_havok_shape_description();
};

struct s_havok_convex_description : s_havok_shape_description
{
	s_havok_convex_description();
};

struct s_havok_radius_description : s_havok_convex_description
{
	float radius;

	s_havok_radius_description();
};

// Defaults use a float radius. s_havok_capsule_values copies its bits as a word.
struct s_havok_capsule_description : s_havok_radius_description
{
	__m128 endpoint_a;
	__m128 endpoint_b;

	s_havok_capsule_description()
	{
		endpoint_a.m128_f32[0] = 0.0f;
		endpoint_a.m128_f32[1] = 0.0f;
		endpoint_a.m128_f32[2] = 0.0f;
		endpoint_a.m128_f32[3] = 0.0f;
		endpoint_b.m128_f32[0] = 1.0f;
		endpoint_b.m128_f32[1] = 0.0f;
		endpoint_b.m128_f32[2] = 0.0f;
		endpoint_b.m128_f32[3] = 0.0f;
	}
};

// Constructs a capsule description in the memory given, with the user value 0, the default radius
// (g_havok_default_convex_radius) and a segment from the origin to (1, 0, 0).
// @retail 0x2df380
void __cdecl havok_capsule_type_init_description(void *memory)
{
	new (memory) s_havok_capsule_description;
}
