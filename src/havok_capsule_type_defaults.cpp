// @flags /O2 /GL- /GX
// The default description of a capsule.
#include <new>
#include <xmmintrin.h>
#include "havok_capsule_type_defaults.h"

// The settings a capsule is built with: a user value (field_0), a radius (field_4) and the two ends of its
// segment.
struct s_havok_shape_description
{
	long field_0;

	s_havok_shape_description();
};

struct s_havok_convex_description : s_havok_shape_description
{
	s_havok_convex_description();
};

struct s_havok_radius_description : s_havok_convex_description
{
	float field_4;

	s_havok_radius_description();
};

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
