// @flags /O2 /GL- /GX
// The sphere factory copies the user value and radius from the rounded primitive settings.
#include "havok_shape_base.h"
#include "havok_sphere_type_create.h"

#include "havok_allocated_sphere.h"

// @retail 0x2df400
c_havok_allocated_sphere *__cdecl havok_sphere_type_create(s_havok_rounded_primitive_settings const &info)
{
	return new c_havok_allocated_sphere(info);
}
