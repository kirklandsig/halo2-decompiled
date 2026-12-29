// @flags /O2 /GL- /GX
// The default description of a capsule.
#include <new>
#include <xmmintrin.h>
#include "physlib_shape_descriptions.h"
#include "physlib_capsule_type_defaults.h"

// Defaults use a float radius. s_physlib_capsule_values copies its bits as a word.
struct s_physlib_capsule_description : s_physlib_radius_description
{
	__m128 endpoint_a;
	__m128 endpoint_b;

	s_physlib_capsule_description()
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
// (g_physlib_default_convex_radius) and a segment from the origin to (1, 0, 0).
// @retail 0x2df380
void __cdecl physlib_capsule_type_init_description(void *memory)
{
	new (memory) s_physlib_capsule_description;
}
