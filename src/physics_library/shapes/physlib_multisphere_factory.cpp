// @flags /O2 /GL- /GX
// The shape factory allocates a multisphere collision shape with its own copy of the sphere centers and radii.
// The caller must keep the sphere count within the shape's capacity.

#include "allocated_primitive_shapes.h"
#include "physlib_multisphere_factory.h"

// @retail 0x2fc550
c_physlib_allocated_sphere_set *__cdecl physlib_multisphere_type_create(s_physlib_sphere_set_info const &info)
{
	return new c_physlib_allocated_sphere_set(info);
}
