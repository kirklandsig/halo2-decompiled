// @flags /O2 /GL- /GX
// The shape list factory builds a collision shape from a description of its children and filters.
#include "physics_shape_list.h"
#include "havok_shape_list_factory.h"

// Creates a new shape list from the description.
// The caller receives a pointer to the reference header at the start of the new list.
// @retail 0x2fde40
c_havok_referenced_object *__cdecl havok_shape_list_create(s_havok_shape_list_info const *lists)
{
	return (c_havok_referenced_object *)new c_physics_shape_list(lists);
}
