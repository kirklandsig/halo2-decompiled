// @flags /O2 /GL- /GX
// Havok (third-party physics library): constructing, in place, an object
// holding two empty arrays.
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

struct s_havok_empty_list_description : s_havok_convex_description
{
	s_havok_empty_shape_array first;
	s_havok_empty_shape_array second;
};

// Initializes a shape list description with empty arrays for children and filters.
// @retail 0x2fdea0
void __cdecl havok_shape_list_init_description(void *memory)
{
	new (memory) s_havok_empty_list_description();
}
