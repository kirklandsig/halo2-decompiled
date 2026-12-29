// @flags /O2 /GL- /GX
// The physics type system builds a sphere set description in the supplied memory.
// The user value starts at zero and the sphere array starts empty.

#include <new>
#include "physlib_shape_descriptions.h"
#include "physlib_multisphere_defaults.h"

struct s_physlib_default_multisphere_info : s_physlib_convex_description
{
	s_physlib_empty_shape_array items;
};

// @retail 0x2fc5b0
void __cdecl physlib_multisphere_type_init_description(void *memory)
{
	new (memory) s_physlib_default_multisphere_info();
}
