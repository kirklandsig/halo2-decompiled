// @flags /O2 /GL- /GX
// Havok (third-party physics library): creating a box from its description.
#include "allocated_primitive_shapes.h"

// Allocates a box using the user value, radius and half extents in its description.
// @retail 0x2fe270
c_havok_allocated_box *__cdecl havok_box_type_create(s_havok_rounded_primitive_settings const &info)
{
	return new c_havok_allocated_box(info);
}
