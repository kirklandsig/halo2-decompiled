// @flags /O2 /GL- /GX
// The physics type system builds a sphere set description in the supplied memory.
// The user value starts at zero and the sphere array starts empty.

#include <new>
#include "havok_shape_descriptions.h"
#include "havok_multisphere_defaults.h"

struct s_havok_default_multisphere_info : s_havok_convex_description
{
	s_havok_empty_shape_array items;
};

// @retail 0x2fc5b0
void __cdecl havok_multisphere_type_init_description(void *memory)
{
	new (memory) s_havok_default_multisphere_info();
}
