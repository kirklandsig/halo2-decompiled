// @flags /O2 /GL-
// The export callback saves the list's user value and splits child shapes and collision filters
// into separate arrays. A child and its filter occupy the same index in their respective arrays.

#include "physics_shape_list.h"
#include "physlib_shape_list_export.h"

// @retail 0x2fde10
void __cdecl physlib_shape_list_export_description(c_physlib_shape_list_storage const *object, s_physlib_shape_list_info *description)
{
	object->physlib_shape_list_export_entries(description);
}
