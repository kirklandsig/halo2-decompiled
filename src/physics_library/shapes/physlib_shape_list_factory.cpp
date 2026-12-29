// @flags /O2 /GL- /GX
// Builds a shape list, a collision shape made of child shapes, from a description, the record of its children and
// their collision filters. The type descriptor of shape lists holds this function as a callback.
#include "physics_shape_list.h"
#include "physlib_shape_list_factory.h"

// Creates a new shape list from the description.
// The result points to the reference header at the start of the new list.
// @retail 0x2fde40
c_physlib_referenced_object *__cdecl physlib_shape_list_create(s_physlib_shape_list_info const *description)
{
	return (c_physlib_referenced_object *)new c_physics_shape_list(description);
}
