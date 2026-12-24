// @flags /O2 /GL-
// Havok (third-party physics library): the type descriptor of the contact listener shape. Its parent is the
// descriptor of the shape base, and it has no name, callbacks or members of its own.

#include "shape_contact_listener.h"
#include "havok_type_descriptor.h"

struct s_havok_shape_base_type;
extern s_havok_shape_base_type g_havok_shape_base_type;

struct s_havok_contact_listener_type
{
    c_havok_type_descriptor fields;
};

s_havok_contact_listener_type g_havok_contact_listener_type = {
    c_havok_type_descriptor(0, (long)&g_havok_shape_base_type, 0, 4, 0, 0, 0, 0)
};

// Returns the type descriptor.
// @retail 0x2fdfa0
void *c_shape_contact_listener::v3()
{
    return &g_havok_contact_listener_type;
}
