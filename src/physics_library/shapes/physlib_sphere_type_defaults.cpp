// @flags /O2 /GL- /GX
// The sphere type callback constructs a description in the caller's storage.
// The radius starts at the default for convex shapes.
#include <new>
#include "physlib_shape_descriptions.h"
#include "physlib_sphere_type_defaults.h"

// @retail 0x2df460
void __cdecl physlib_sphere_type_init_description(void *memory)
{
	new (memory) s_physlib_radius_description;
}
