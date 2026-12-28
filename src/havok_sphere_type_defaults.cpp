// @flags /O2 /GL- /GX
// The sphere type callback constructs a description in the caller's storage.
// The radius starts at the default for convex shapes.
#include <new>
#include "havok_shape_descriptions.h"
#include "havok_sphere_type_defaults.h"

// @retail 0x2df460
void __cdecl havok_sphere_type_init_description(void *memory)
{
	new (memory) s_havok_radius_description;
}
