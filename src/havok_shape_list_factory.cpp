// @flags /O2 /GL- /GX
// Havok (third-party physics library): makes a new object over two lists of
// shapes (0x2fc390).
#include "physics_shape_list.h"

// The descriptor returns the shared reference header at the start of the shape.
// @retail 0x2fde40
c_havok_referenced_object *__cdecl havok_shape_list_create(s_havok_shape_list_info const *lists)
{
	return (c_havok_referenced_object *)new c_physics_shape_list(lists);
}
