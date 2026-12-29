// @flags /O2 /GL-
// The type descriptor of the contact listener shape. Its parent is the descriptor of the shape base, and it has no
// name, callbacks or members of its own.

#include "shape_contact_listener.h"
#include "physlib_type_descriptor.h"
#include "physlib_shape_user_value.h"

enum
{
	k_shape_description_size = 4
};

struct s_physlib_contact_listener_type
{
	c_physlib_type_descriptor fields;
};

s_physlib_contact_listener_type g_physlib_contact_listener_type = {
	c_physlib_type_descriptor(0, (long)&g_physlib_shape_base_type, 0, k_shape_description_size, 0, 0, 0, 0)
};

// @retail 0x2fdfa0
void *c_shape_contact_listener::get_type_descriptor()
{
	return &g_physlib_contact_listener_type;
}
