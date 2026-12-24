// @flags /O2 /GL- /GX
// Havok (third-party physics library): constructing, in place, an object
// holding an empty array.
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

// an array whose storage starts empty and unowned (top bit of the capacity)
struct s_havok_empty_shape_array
{
	void *data;
	long size;
	unsigned long capacity_and_flags;

	s_havok_empty_shape_array() : data(0), size(0), capacity_and_flags(0x80000000) {}
};

struct s_havok_default_multisphere_info : s_havok_convex_description
{
	s_havok_empty_shape_array items;
};

// Initializes the sphere set description in place with a zero user value and an empty array.
// @retail 0x2fc5b0
void __cdecl havok_multisphere_type_init_description(void *memory)
{
	new (memory) s_havok_default_multisphere_info();
}
