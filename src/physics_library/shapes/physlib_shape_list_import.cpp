// @flags /O2 /GL-
// Updates the user value and collision filters of an existing shape list from a description.
// The type descriptor of shape lists holds this function as a callback.

#include "physlib_shape_list_import.h"

// Copies the description's user value into the list and leaves the child shapes in place.
// Filters change only if the description supplies one per child.
// @retail 0x2fde20
void __cdecl physlib_shape_list_apply_description(c_physlib_shape_list_update_view *object, s_physlib_shape_list_settings const *description)
{
	object->physlib_shape_list_apply_settings(description);
}
