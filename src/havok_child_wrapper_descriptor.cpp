// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "descriptor_callbacks.h"
#include "havok_bsp_rigid_body.h"

extern descriptor_callback const g_havok_child_wrapper_callback_table[6];
struct s_havok_shape_base_type;
extern s_havok_shape_base_type g_havok_shape_base_type;

struct s_havok_child_wrapper_descriptor
{
	c_havok_type_descriptor fields;
};

s_havok_child_wrapper_descriptor g_havok_child_wrapper_type = {
	c_havok_type_descriptor(0, (long)&g_havok_shape_base_type, g_havok_child_wrapper_callback_table, 8, 0, 0, 0, 0) // verified at 0x378dd0
};

// @retail 0x2fbfe0
void *c_havok_child_shape_wrapper::v3()
{
    return &g_havok_child_wrapper_type;
}
