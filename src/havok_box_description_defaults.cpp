// @flags /O2 /GL- /GX
// Havok (third-party physics library): constructing a description with a
// vector of (1, 1, 1, 0) in place.
#include <new>
#include <xmmintrin.h>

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

struct s_havok_default_box_description : s_havok_radius_description
{
	__m128 half_extents;

	s_havok_default_box_description()
	{
		half_extents.m128_f32[0] = 1.0f;
		half_extents.m128_f32[1] = 1.0f;
		half_extents.m128_f32[2] = 1.0f;
		half_extents.m128_f32[3] = 0.0f;
	}
};

// Constructs a box description in place with the default radius and all three half extents set to one.
// @retail 0x2fe2d0
void __cdecl havok_box_type_init_description(void *memory)
{
	new (memory) s_havok_default_box_description;
}
