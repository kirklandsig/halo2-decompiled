// @flags /O2 /GL- /GX
// The shape factory allocates a collision shape with its own copy of the sphere centres and radii.

#include "allocated_primitive_shapes.h"
#include "havok_multisphere_factory.h"

// @retail 0x2fc550
c_havok_allocated_sphere_set *__cdecl havok_multisphere_type_create(s_havok_sphere_set_info const &info)
{
	return new c_havok_allocated_sphere_set(info);
}
