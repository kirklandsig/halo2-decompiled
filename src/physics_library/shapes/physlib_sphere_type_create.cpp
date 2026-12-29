// @flags /O2 /GL- /GX
// The sphere factory copies the user value and radius from the rounded primitive settings.
#include "physlib_shape_base.h"
#include "physlib_sphere_type_create.h"

#include "physlib_allocated_sphere.h"

// @retail 0x2df400
c_physlib_allocated_sphere *__cdecl physlib_sphere_type_create(s_physlib_rounded_primitive_settings const &info)
{
	return new c_physlib_allocated_sphere(info);
}
