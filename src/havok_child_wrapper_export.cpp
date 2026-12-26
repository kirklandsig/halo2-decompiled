// @flags /O2 /GL-
// Havok (third-party physics library): copying out the description of the shape that wraps one other shape.
// It is one of the callbacks in g_havok_child_wrapper_callback_table.

#include "havok_child_wrapper_export.h"

#include "havok_shape_export.h"

// Copies the user value and the pointer to the child. The child's reference count stays as it is.
// @retail 0x2fbfd0
void __cdecl havok_child_wrapper_export(c_havok_shape_export_view const *wrapper, s_havok_shape_export_values *description)
{
	wrapper->havok_shape_export_common_fields(description);
}
