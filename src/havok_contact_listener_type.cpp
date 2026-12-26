// @flags /O2 /GL-
// Havok (third-party physics library): the type descriptor of the contact listener shape. Its parent is the
// descriptor of the shape base, and it has no name, callbacks or members of its own.

#include "shape_contact_listener.h"
#include "havok_type_descriptor.h"
#include "havok_shape_user_value.h"

enum
{
	k_shape_description_size = 4
};

struct s_havok_contact_listener_type
{
	c_havok_type_descriptor fields;
};

s_havok_contact_listener_type g_havok_contact_listener_type = {
	c_havok_type_descriptor(0, (long)&g_havok_shape_base_type, 0, k_shape_description_size, 0, 0, 0, 0)
};

// @retail 0x2fdfa0
void *c_shape_contact_listener::get_type_descriptor()
{
	return &g_havok_contact_listener_type;
}
