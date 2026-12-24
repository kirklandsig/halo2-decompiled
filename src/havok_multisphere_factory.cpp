// @flags /O2 /GL- /GX
// Havok (third-party physics library): creating the object holding a copy of
// a list of points from its description.
#include "allocated_primitive_shapes.h"

// Creates a shape containing a copy of the supplied sphere centers and radii.
// @retail 0x2fc550
c_havok_allocated_sphere_set *__cdecl havok_multisphere_type_create(s_havok_sphere_set_info const &info)
{
	return new c_havok_allocated_sphere_set(info);
}
