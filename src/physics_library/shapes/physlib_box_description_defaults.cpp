// @flags /O2 /GL- /GX
// The default settings of a box shape. It is one of the callbacks in g_physlib_box_shape_callback_table.
#include <new>
#include <xmmintrin.h>
#include "physlib_shape_descriptions.h"
#include "physlib_box_description_defaults.h"

// Defaults use a float radius. s_physlib_box_description copies its bits as a word.
struct s_physlib_default_box_description : s_physlib_radius_description
{
	__m128 half_extents;

	s_physlib_default_box_description()
	{
		half_extents.m128_f32[0] = 1.0f;
		half_extents.m128_f32[1] = 1.0f;
		half_extents.m128_f32[2] = 1.0f;
		half_extents.m128_f32[3] = 0.0f;
	}
};

// Constructs a box description in the memory given, with the default radius (g_physlib_default_convex_radius)
// and all three half extents set to one.
// @retail 0x2fe2d0
void __cdecl physlib_box_type_init_description(void *memory)
{
	new (memory) s_physlib_default_box_description;
}
