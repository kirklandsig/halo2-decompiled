// @flags /O2 /GL-
// The type descriptor of the shape that wraps one other shape. It names its parent descriptor and the callbacks for its
// 8-byte description, which holds the user value and the child pointer. The type has no name and declares no items or
// members of its own.
#include "descriptor_callbacks.h"
#include "physlib_bsp_rigid_body.h"
#include "physlib_shape_user_value.h"

enum
{
	k_type_descriptor_callback_count = 6,
	k_child_wrapper_description_size = 8
};

extern descriptor_callback const g_physlib_child_wrapper_callback_table[k_type_descriptor_callback_count];

struct s_physlib_child_wrapper_descriptor
{
	c_physlib_type_descriptor fields;
};

s_physlib_child_wrapper_descriptor g_physlib_child_wrapper_type = {
	c_physlib_type_descriptor(0, (long)&g_physlib_shape_base_type, g_physlib_child_wrapper_callback_table,
		k_child_wrapper_description_size, 0, 0, 0, 0)
};

// Gives the type descriptor of the wrapper.
// @retail 0x2fbfe0
void *c_physlib_child_shape_wrapper::get_type_descriptor()
{
	return &g_physlib_child_wrapper_type;
}
