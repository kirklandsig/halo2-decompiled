// @flags /O2 /GL-
// The description callback updates a shape list's user value and collision filters in place.

#include "havok_shape_list_import.h"

// Copies the description's user value into the list and leaves the child shapes in place.
// Filters change only if the description supplies one per child.
// @retail 0x2fde20
void __cdecl havok_shape_list_apply_description(c_havok_shape_list_filters *object, s_havok_shape_list_settings const *description)
{
	object->havok_shape_list_apply_filters(description);
}
