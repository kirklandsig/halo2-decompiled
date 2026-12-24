// @flags /O2 /GL- /GX
// Havok (third-party physics library): constructing a description in place.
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

// Constructs the default description of a sphere in the given memory.
// @retail 0x2df460
void __cdecl havok_sphere_type_init_description(void *memory)
{
	new (memory) s_havok_radius_description;
}
