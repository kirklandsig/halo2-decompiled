// @flags /O2 /GL-
// Havok (third-party physics library): a sphere on the heap, built from a description: a radius around its
// own origin.
#include "havok_shape_base.h"
#include "layout_checks.h"
#if GAME_BUILD
#include "havok_allocated_sphere.h"
#else

class c_havok_allocated_sphere : public c_havok_rounded_shape_base
{
public:
	HAVOK_REFERENCED_NEW(k_havok_shape_memory_tag)

	c_havok_allocated_sphere(s_havok_rounded_primitive_settings const &info);
};
#endif

// The base class keeps all there is to a sphere: the user value and the radius.
// @retail 0x2deff0
c_havok_allocated_sphere::c_havok_allocated_sphere(s_havok_rounded_primitive_settings const &info) : c_havok_rounded_shape_base(info)
{
}
