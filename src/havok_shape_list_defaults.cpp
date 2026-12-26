// @flags /O2 /GL- /GX
// A new shape list description starts with empty arrays for child shapes and collision filters.
#include <new>
#include "havok_shape_list_defaults.h"

struct s_havok_shape_description
{
	long user_value;

	s_havok_shape_description();
};

struct s_havok_convex_description : s_havok_shape_description
{
	s_havok_convex_description();
};

// The high bit of the capacity marks storage that the array does not own.
struct s_havok_empty_shape_array
{
	void *data;
	long size;
	unsigned long capacity_and_flags;

	s_havok_empty_shape_array() : data(0), size(0), capacity_and_flags(0x80000000) {}
};

// Initialize both arrays of s_havok_shape_list_info without allocating entries.
struct s_havok_empty_list_description : s_havok_convex_description
{
	s_havok_empty_shape_array child_shapes;
	s_havok_empty_shape_array child_filters;
};

// The caller supplies the memory for the description.
// @retail 0x2fdea0
void __cdecl havok_shape_list_init_description(void *memory)
{
	new (memory) s_havok_empty_list_description();
}
