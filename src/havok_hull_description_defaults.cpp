// @flags /O2 /GL- /GX
// A new hull description starts with the shared convex radius and empty vertex and plane arrays.
// The high bit in each capacity tells the destructor that the array owns no storage.

#include <new>
#include "havok_hull_description_defaults.h"

#define k_havok_array_unowned_flag 0x80000000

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

// The constructor initializes the array words directly. Export uses s_havok_convex_hull_description.
struct s_havok_default_hull_info : s_havok_radius_description
{
	unsigned long vertices_data;
	unsigned long vertex_count;
	unsigned long vertices_capacity_flags;
	unsigned long planes_data;
	unsigned long plane_count;
	unsigned long planes_capacity_flags;

	s_havok_default_hull_info()
	{
		vertices_data = 0;
		vertex_count = 0;
		vertices_capacity_flags = k_havok_array_unowned_flag;
		planes_data = 0;
		plane_count = 0;
		planes_capacity_flags = k_havok_array_unowned_flag;
	}
};

// This callback constructs the description in memory supplied by the caller.
// @retail 0x2fd110
void __cdecl havok_hull_type_init_description(void *memory)
{
	new (memory) s_havok_default_hull_info;
}
