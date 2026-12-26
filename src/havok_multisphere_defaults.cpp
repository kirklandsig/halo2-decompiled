// @flags /O2 /GL- /GX
// The physics type system builds a sphere set description in the supplied memory.
// The user value starts at zero and the sphere array starts empty.

#include <new>
#include "havok_multisphere_defaults.h"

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

// The high bit of the capacity marks storage that the array must leave alone on release.
struct s_havok_empty_shape_array
{
	void *data;
	long size;
	unsigned long capacity_and_flags;

	s_havok_empty_shape_array() : data(0), size(0), capacity_and_flags(k_havok_array_unowned_flag) {}
};

struct s_havok_default_multisphere_info : s_havok_convex_description
{
	s_havok_empty_shape_array items;
};

// @retail 0x2fc5b0
void __cdecl havok_multisphere_type_init_description(void *memory)
{
	new (memory) s_havok_default_multisphere_info();
}
