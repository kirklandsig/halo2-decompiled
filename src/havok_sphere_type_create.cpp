// @flags /O2 /GL- /GX
// The sphere type descriptor uses this factory to allocate a sphere from its radius settings.
#include "havok_shape_base.h"
#include "havok_sphere_type_create.h"

class c_havok_allocated_sphere : public c_havok_rounded_shape_base
{
public:
	REFERENCED_NEW_2D88A0(0x22)

	c_havok_allocated_sphere(s_havok_rounded_primitive_settings const &info);
};

// @retail 0x2df400
c_havok_allocated_sphere *__cdecl havok_sphere_type_create(s_havok_rounded_primitive_settings const &info)
{
	return new c_havok_allocated_sphere(info);
}
