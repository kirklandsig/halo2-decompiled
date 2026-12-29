// @flags /O2 /GL- /GX
// Creates a box shape on the heap from its description.
#include "allocated_primitive_shapes.h"
#include "physlib_box_shape_factory.h"

// Creates a box on the heap and returns a pointer to it. The description supplies the user value,
// the radius and the half extents. This is the create operation of g_physlib_box_shape_type.
// @retail 0x2fe270
c_physlib_allocated_box *__cdecl physlib_box_type_create(s_physlib_rounded_primitive_settings const &info)
{
	return new c_physlib_allocated_box(info);
}
