// @flags /O2 /GL- /GX
// A new shape list description starts with empty arrays for child shapes and collision filters.
#include <new>
#include "havok_shape_descriptions.h"
#include "havok_shape_list_defaults.h"

// This view of s_havok_shape_list_info starts both arrays empty without allocating entries.
// The convex description supplies only the user value, which starts at zero.
struct s_havok_empty_list_description : s_havok_convex_description
{
	s_havok_empty_shape_array child_shapes;
	s_havok_empty_shape_array child_filters;
};

// Constructs a shape list description in memory supplied by the caller.
// The child shape and collision filter arrays start empty.
// @retail 0x2fdea0
void __cdecl havok_shape_list_init_description(void *memory)
{
	new (memory) s_havok_empty_list_description();
}
