// @flags /O2 /GL-
// Copying out the description of the shape that wraps one other shape. It is one of the callbacks in
// g_physlib_child_wrapper_callback_table.

#include "physlib_child_wrapper_export.h"

#include "physlib_shape_export.h"

// Copies the user value and the pointer to the child. The child's reference count stays as it is.
// @retail 0x2fbfd0
void __cdecl physlib_child_wrapper_export(c_physlib_shape_export_view const *wrapper, s_physlib_shape_export_values *description)
{
	wrapper->physlib_shape_export_common_fields(description);
}
