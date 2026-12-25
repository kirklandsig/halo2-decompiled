// @flags /O2 /GL- /GX
// Havok (third-party physics library): creates a box shape on the heap from its description.
#include "allocated_primitive_shapes.h"
#include "havok_box_shape_factory.h"

// The create operation of the type descriptor g_havok_box_shape_type. The description gives the user value,
// the radius and the half extents.
// @retail 0x2fe270
c_havok_allocated_box *__cdecl havok_box_type_create(s_havok_rounded_primitive_settings const &info)
{
	return new c_havok_allocated_box(info);
}
