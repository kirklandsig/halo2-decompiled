// @flags /O2 /GL-
// Havok (third-party physics library): copying out the description of the shape that wraps one other shape.
// It is one of the callbacks in g_havok_child_wrapper_callback_table.

#include "havok_child_wrapper_export.h"

// the description: the user value and the child
struct s_havok_rounded_shape_values
{
	long field_0;
	long field_4;
};

// The wrapper holds its child at field_c, where a rounded shape holds its radius, so one function copies
// either.
class c_havok_rounded_shape_view
{
public:
	char field_0[0xc];
	long field_c;

	void havok_shape_export_common_fields(s_havok_rounded_shape_values *description) const;
};

// Copies the user value and the pointer to the child. The child's reference count stays as it is.
// @retail 0x2fbfd0
void __cdecl havok_child_wrapper_export(c_havok_rounded_shape_view const *wrapper, s_havok_rounded_shape_values *description)
{
	wrapper->havok_shape_export_common_fields(description);
}
