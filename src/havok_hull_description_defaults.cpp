// @flags /O2 /GL- /GX
// Havok (third-party physics library): constructing a description in place,
// with two words of 0x80000000 (-0 as floats) among its zeros.
#include <new>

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

struct s_havok_default_hull_info : s_havok_radius_description
{
	unsigned long vertices_data;
	unsigned long vertex_count;
	unsigned long vertices_capacity_flags;
	unsigned long planes_data;
	unsigned long planes_size;
	unsigned long planes_capacity_flags;

	s_havok_default_hull_info()
	{
		vertices_data = 0;
		vertex_count = 0;
		vertices_capacity_flags = 0x80000000;
		planes_data = 0;
		planes_size = 0;
		planes_capacity_flags = 0x80000000;
	}
};

// Initializes a hull description in place with empty vertex and plane arrays and the default radius.
// @retail 0x2fd110
void __cdecl havok_hull_type_init_description(void *memory)
{
	new (memory) s_havok_default_hull_info;
}
